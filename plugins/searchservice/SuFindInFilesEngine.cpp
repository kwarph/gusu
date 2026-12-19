// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuFindInFilesEngine.h"

#include "SuTextSearch.h"

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFutureSynchronizer>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSet>
#include <QStringDecoder>
#include <QThread>
#include <QtConcurrent/QtConcurrentRun>

#include <algorithm>
#include <array>

QT_BEGIN_NAMESPACE

namespace
{
constexpr qint64 BinaryProbeBytes = 8 * 1024;
constexpr int CancelCheckLines = 64;

struct CompiledGlob
{
    QRegularExpression expression;
    bool directoryOnly { false };
    bool basenameOnly { false };
    QString source;
};

bool compileGlob(const QString& raw, CompiledGlob* out, QString* error)
{
    QString pattern = raw.trimmed();
    if (pattern.isEmpty())
    {
        return false;
    }

    CompiledGlob compiled;
    compiled.source = pattern;
    compiled.directoryOnly = pattern.endsWith(QLatin1Char { '/' });
    if (compiled.directoryOnly)
    {
        pattern.chop(1);
    }

    const bool anchored = pattern.startsWith(QLatin1Char { '/' });
    if (anchored)
    {
        pattern.remove(0, 1);
    }
    if (pattern.isEmpty())
    {
        if (error)
        {
            *error = QCoreApplication::translate("SuFindInFilesEngine", "Invalid file pattern: %1").arg(raw);
        }
        return false;
    }

    compiled.basenameOnly = !anchored && !pattern.contains(QLatin1Char { '/' });

    QString expression;
    QString literal;
    const auto flushLiteral = [&]()
    {
        if (!literal.isEmpty())
        {
            expression += QRegularExpression::escape(literal);
            literal.clear();
        }
    };

    for (int index = 0; index < pattern.size(); ++index)
    {
        const QChar character = pattern.at(index);
        if (character == QLatin1Char { '*' })
        {
            flushLiteral();
            if (index + 1 < pattern.size() && pattern.at(index + 1) == QLatin1Char { '*' })
            {
                ++index;
                if (index + 1 < pattern.size() && pattern.at(index + 1) == QLatin1Char { '/' })
                {
                    // `**/` also matches zero directories, so `**/foo.cpp` finds root foo.cpp.
                    ++index;
                    expression += QStringLiteral("(?:.*/)?");
                }
                else
                {
                    expression += QStringLiteral(".*");
                }
            }
            else
            {
                expression += QStringLiteral("[^/]*");
            }
        }
        else if (character == QLatin1Char { '?' })
        {
            flushLiteral();
            expression += QStringLiteral("[^/]");
        }
        else
        {
            literal.append(character);
        }
    }
    flushLiteral();

    compiled.expression.setPattern(QStringLiteral("\\A") + expression + QStringLiteral("\\z"));
    if (!compiled.expression.isValid())
    {
        if (error)
        {
            *error = QCoreApplication::translate("SuFindInFilesEngine", "Invalid file pattern: %1").arg(raw);
        }
        return false;
    }

    *out = compiled;
    return true;
}

bool compileGlobs(const QStringList& patterns, QList<CompiledGlob>* out, QString* error)
{
    out->clear();
    for (const QString& pattern : patterns)
    {
        if (pattern.trimmed().isEmpty())
        {
            continue;
        }
        CompiledGlob compiled;
        if (!compileGlob(pattern, &compiled, error))
        {
            return false;
        }
        out->append(compiled);
    }
    return true;
}

bool globMatches(const CompiledGlob& glob, const QString& relativePath, bool isDirectory)
{
    if (glob.directoryOnly && !isDirectory)
    {
        return false;
    }

    const QString subject = glob.basenameOnly ? QFileInfo { relativePath }.fileName() : relativePath;
    if (glob.expression.match(subject).hasMatch())
    {
        return true;
    }

    // A directory pattern such as `build/**` has to prune the `build` directory itself, so
    // test the trailing slash form too.
    return isDirectory && !glob.basenameOnly && glob.expression.match(relativePath + QLatin1Char { '/' }).hasMatch();
}

bool matchesAny(const QList<CompiledGlob>& globs, const QString& relativePath, bool isDirectory)
{
    for (const CompiledGlob& glob : globs)
    {
        if (globMatches(glob, relativePath, isDirectory))
        {
            return true;
        }
    }
    return false;
}

bool isFixedIgnoredDirectory(const QString& name)
{
    return name == QLatin1String { ".git" } || name == QLatin1String { ".cache" } || name == QLatin1String { ".gusu" };
}

QString cleanPath(const QString& path)
{
    return QDir::cleanPath(QFileInfo { path }.absoluteFilePath());
}

bool isUnder(const QString& path, const QString& directory)
{
    return path == directory || path.startsWith(directory + QLatin1Char { '/' });
}

QString relativePathFor(const QString& root, const QString& absolutePath)
{
    return QDir::fromNativeSeparators(QDir { root }.relativeFilePath(absolutePath));
}

QString translate(const char* text)
{
    return QCoreApplication::translate("SuFindInFilesEngine", text);
}

SuSearchEnd failedEnd(const QString& message)
{
    SuSearchEnd end;
    end.reason = SuSearchEnd::Reason::Failed;
    end.message = message;
    return end;
}

unsigned char asciiLower(unsigned char character)
{
    return character >= 'A' && character <= 'Z' ? static_cast<unsigned char>(character + ('a' - 'A')) : character;
}

/// Case-insensitive search for an ASCII needle. Boyer-Moore-Horspool on raw bytes; QByteArray has
/// no case-insensitive indexOf and folding a whole file would give back the allocation the
/// prefilter is meant to avoid.
bool containsAsciiCaseInsensitive(const QByteArray& text, const QByteArray& needle)
{
    const qsizetype needleSize = needle.size();
    const qsizetype textSize = text.size();
    if (needleSize == 0)
    {
        return true;
    }
    if (textSize < needleSize)
    {
        return false;
    }

    std::array<qsizetype, 256> skip;
    skip.fill(needleSize);
    for (qsizetype index = 0; index + 1 < needleSize; ++index)
    {
        skip[asciiLower(static_cast<unsigned char>(needle.at(index)))] = needleSize - 1 - index;
    }

    const auto* haystack = reinterpret_cast<const unsigned char*>(text.constData());
    const auto* needleData = reinterpret_cast<const unsigned char*>(needle.constData());
    for (qsizetype position = 0; position <= textSize - needleSize;)
    {
        qsizetype index = needleSize - 1;
        while (index >= 0 && asciiLower(haystack[position + index]) == asciiLower(needleData[index]))
        {
            --index;
        }
        if (index < 0)
        {
            return true;
        }
        position += skip[asciiLower(haystack[position + needleSize - 1])];
    }
    return false;
}
} // namespace

SuFindInFilesFinish SuFindInFilesScanner::scan(const SuFindInFilesQuery& query,
                                               const BatchHandler& onBatch,
                                               const CancelHandler& isCancelled,
                                               SuFindInFilesScanBudget* budget) const
{
    SuFindInFilesFinish finish;

    if (query.pattern.isEmpty())
    {
        finish.end = failedEnd(translate("The search pattern is empty."));
        return finish;
    }

    QRegularExpression expression;
    if (query.regex)
    {
        expression.setPattern(query.pattern);
        expression.setPatternOptions(query.caseSensitive ? QRegularExpression::NoPatternOption :
                                                           QRegularExpression::CaseInsensitiveOption);
        if (!expression.isValid())
        {
            finish.end = failedEnd(translate("Invalid regular expression: %1").arg(expression.errorString()));
            return finish;
        }
    }

    QList<CompiledGlob> includeGlobs;
    QList<CompiledGlob> excludeGlobs;
    QString globError;
    if (!compileGlobs(query.includeGlobs, &includeGlobs, &globError) ||
        !compileGlobs(query.excludeGlobs, &excludeGlobs, &globError))
    {
        finish.end = failedEnd(globError);
        return finish;
    }

    QStringList roots;
    for (const QString& root : query.roots)
    {
        const QString clean = cleanPath(root);
        if (!clean.isEmpty() && !roots.contains(clean) && QFileInfo { clean }.isDir())
        {
            roots.append(clean);
        }
    }
    roots.sort();

    QStringList explicitFiles;
    for (const QString& file : query.files)
    {
        const QString clean = cleanPath(file);
        if (!clean.isEmpty() && !explicitFiles.contains(clean))
        {
            explicitFiles.append(clean);
        }
    }
    explicitFiles.sort();

    QStringList excludedDirectories;
    for (const QString& directory : query.excludedDirectories)
    {
        const QString clean = cleanPath(directory);
        if (!clean.isEmpty() && !excludedDirectories.contains(clean))
        {
            excludedDirectories.append(clean);
        }
    }

    const auto isExcluded = [&excludedDirectories](const QString& path)
    {
        for (const QString& directory : excludedDirectories)
        {
            if (isUnder(path, directory))
            {
                return true;
            }
        }
        return false;
    };

    QHash<QString, QString> overrides;
    for (auto it = query.bufferOverrides.constBegin(); it != query.bufferOverrides.constEnd(); ++it)
    {
        if (!it.key().isEmpty())
        {
            overrides.insert(cleanPath(it.key()), it.value());
        }
    }

    const auto cancelled = [&]()
    {
        return isCancelled && isCancelled();
    };

    SuFindInFilesScanBudget localBudget;
    SuFindInFilesScanBudget& counters = budget ? *budget : localBudget;
    // A literal query can be checked against the raw UTF-8 bytes before decoding the whole
    // file. Most files in a large tree do not contain the query at all, and decoding plus the
    // QString line split below used to dominate a Find in Files run. The check must stay
    // conservative: a case-insensitive ASCII pattern can match a non-ASCII code point that
    // case-folds to it (for example the Kelvin sign), so a miss on a file that contains bytes
    // above 0x7F is not conclusive.
    const bool literalPrefilter = !query.regex && (query.caseSensitive || [&query]()
    {
        for (const QChar character : query.pattern)
        {
            if (character.unicode() > 0x7F)
            {
                return false;
            }
        }
        return true;
    }());
    const QByteArray literalBytes = literalPrefilter ? query.pattern.toUtf8() : QByteArray {};
    const auto skippedCount = [&counters]()
    {
        return counters.skipped.load(std::memory_order_relaxed);
    };
    const auto markSkipped = [&counters]()
    {
        counters.skipped.fetch_add(1, std::memory_order_relaxed);
    };
    const auto isTruncated = [&counters]()
    {
        return counters.truncated.load(std::memory_order_relaxed);
    };

    QList<SuSearchMatch> batch;
    QElapsedTimer elapsed;
    elapsed.start();

    const auto flush = [&]()
    {
        if (!batch.isEmpty() && onBatch)
        {
            onBatch(batch);
        }
        batch.clear();
        elapsed.restart();
    };

    const auto addMatch = [&](const QString& path, int lineNumber, int start, int length, const QString& lineText,
                              const QStringList& captures = {})
    {
        if (counters.found.fetch_add(1, std::memory_order_relaxed) >= query.maxMatches)
        {
            counters.truncated.store(true, std::memory_order_relaxed);
            return false;
        }

        SuSearchMatch match;
        match.path = path;
        match.range.start = { lineNumber, start };
        match.range.end = { lineNumber, start + length };
        match.lineText = lineText;
        match.captures = captures;
        batch.append(match);

        if (batch.size() >= query.batchSize || elapsed.elapsed() >= query.batchIntervalMs)
        {
            flush();
            if (cancelled())
            {
                return false;
            }
        }
        return true;
    };

    const auto scanText = [&](const QString& path, const QString& text)
    {
        int lineNumber = 0;
        int offset = 0;
        int linesSinceCheck = 0;

        while (offset <= text.size())
        {
            if (isTruncated())
            {
                return false;
            }
            if (++linesSinceCheck >= CancelCheckLines)
            {
                linesSinceCheck = 0;
                if (cancelled())
                {
                    return false;
                }
            }

            const int newline = text.indexOf(QLatin1Char { '\n' }, offset);
            const int lineEnd = newline < 0 ? text.size() : newline;
            QString line = text.mid(offset, lineEnd - offset);
            if (line.endsWith(QLatin1Char { '\r' }))
            {
                line.chop(1);
            }

            int from = 0;
            int matchesSinceCheck = 0;
            while (from <= line.size())
            {
                if (++matchesSinceCheck >= CancelCheckLines)
                {
                    matchesSinceCheck = 0;
                    if (cancelled())
                    {
                        return false;
                    }
                }

                if (query.regex)
                {
                    const QRegularExpressionMatch match = expression.match(line, from);
                    if (!match.hasMatch())
                    {
                        break;
                    }

                    const int position = match.capturedStart();
                    const int length = match.capturedLength();
                    if (length == 0)
                    {
                        // Zero-length matches are skipped and the cursor advances by one
                        // character so `^`, `$` or `a*` cannot loop forever.
                        from = position + 1;
                        continue;
                    }

                    if (!query.wholeWords || SuTextSearch::isWholeWord(line, position, length))
                    {
                        if (!addMatch(path, lineNumber, position, length, line, match.capturedTexts()))
                        {
                            return false;
                        }
                    }

                    const int next = position + length;
                    if (next <= from)
                    {
                        break;
                    }
                    from = next;
                    continue;
                }

                const int position = query.caseSensitive ? line.indexOf(query.pattern, from, Qt::CaseSensitive) :
                                                           line.indexOf(query.pattern, from, Qt::CaseInsensitive);
                if (position < 0)
                {
                    break;
                }

                if (!query.wholeWords || SuTextSearch::isWholeWord(line, position, query.pattern.size()))
                {
                    if (!addMatch(path, lineNumber, position, query.pattern.size(), line))
                    {
                        return false;
                    }
                }
                from = position + query.pattern.size();
            }

            if (newline < 0)
            {
                break;
            }
            offset = newline + 1;
            ++lineNumber;
        }

        return true;
    };

    const auto scanFile = [&](const QString& path, const QString& text, bool fromBuffer) -> bool
    {
        Q_UNUSED(fromBuffer)
        if (text.isEmpty())
        {
            return true;
        }
        if (text.size() > query.maxFileBytes)
        {
            markSkipped();
            return true;
        }

        // A UTF-8 BOM is not part of the editor's text; drop it so line/character offsets
        // match what navigation and the panel show.
        const QString body = text.startsWith(QChar(0xFEFF)) ? text.mid(1) : text;
        return scanText(path, body);
    };

    const auto scanDiskFile = [&](const QString& path) -> bool
    {
        const QFileInfo info { path };
        if (!info.isFile())
        {
            return true;
        }
        if (info.size() > query.maxFileBytes)
        {
            markSkipped();
            return true;
        }

        QFile file { path };
        if (!file.open(QIODevice::ReadOnly))
        {
            markSkipped();
            return true;
        }

        const QByteArray bytes = file.readAll();
        if (bytes.size() > query.maxFileBytes)
        {
            markSkipped();
            return true;
        }
        if (bytes.left(static_cast<int>(qMin<qint64>(BinaryProbeBytes, bytes.size()))).contains('\0'))
        {
            markSkipped();
            return true;
        }

        if (literalPrefilter)
        {
            bool present = query.caseSensitive ? bytes.indexOf(literalBytes) >= 0 :
                                                 containsAsciiCaseInsensitive(bytes, literalBytes);
            if (!present && !query.caseSensitive)
            {
                // Only a file that is pure ASCII cannot hide a case-fold match on a code point
                // above 0x7F. Files with any high byte still take the decoding path.
                present = std::any_of(bytes.cbegin(), bytes.cend(), [](char byte)
                {
                    return static_cast<unsigned char>(byte) > 0x7F;
                });
            }
            if (!present)
            {
                ++finish.filesScanned;
                return true;
            }
        }

        QStringDecoder decoder { QStringDecoder::Utf8 };
        QString text = decoder.decode(bytes);
        if (decoder.hasError())
        {
            markSkipped();
            return true;
        }

        ++finish.filesScanned;
        return scanFile(path, text, false);
    };

    QSet<QString> visitedFiles;
    QSet<QString> visitedDirs;

    for (const QString& root : roots)
    {
        if (cancelled())
        {
            flush();
            finish.end.reason = SuSearchEnd::Reason::Cancelled;
            finish.end.skippedFiles = skippedCount();
            return finish;
        }

        QStringList pending { root };
        while (!pending.isEmpty())
        {
            const QString directory = pending.takeLast();
            if (visitedDirs.contains(directory))
            {
                continue;
            }
            visitedDirs.insert(directory);

            const QFileInfoList entries = QDir { directory }.entryInfoList(
                QDir::Dirs | QDir::Files | QDir::NoSymLinks | QDir::NoDotAndDotDot, QDir::Name);
            QStringList subdirectories;
            for (const QFileInfo& entry : entries)
            {
                const QString absolute = cleanPath(entry.absoluteFilePath());
                const QString relative = relativePathFor(root, absolute);

                if (entry.isDir())
                {
                    if (isFixedIgnoredDirectory(entry.fileName()) || matchesAny(excludeGlobs, relative, true))
                    {
                        continue;
                    }
                    if (!visitedDirs.contains(absolute))
                    {
                        subdirectories.append(absolute);
                    }
                    continue;
                }

                if (!entry.isFile())
                {
                    continue;
                }
                if (isExcluded(absolute) || matchesAny(excludeGlobs, relative, false) ||
                    (!includeGlobs.isEmpty() && !matchesAny(includeGlobs, relative, false)))
                {
                    continue;
                }
                if (visitedFiles.contains(absolute))
                {
                    continue;
                }
                visitedFiles.insert(absolute);

                bool keepGoing = true;
                const auto override = overrides.constFind(absolute);
                if (override != overrides.constEnd())
                {
                    keepGoing = scanFile(absolute, override.value(), true);
                }
                else
                {
                    keepGoing = scanDiskFile(absolute);
                }

                if (cancelled())
                {
                    flush();
                    finish.end.reason = SuSearchEnd::Reason::Cancelled;
                    finish.end.skippedFiles = skippedCount();
                    return finish;
                }

                if (!keepGoing || isTruncated())
                {
                    flush();
                    finish.end.reason = SuSearchEnd::Reason::Completed;
                    finish.end.skippedFiles = skippedCount();
                    finish.end.truncated = isTruncated();
                    return finish;
                }
            }

            for (int index = subdirectories.size() - 1; index >= 0; --index)
            {
                pending.append(subdirectories.at(index));
            }
        }
    }

    // Exact files requested by the scope (selected resources, open editors). They may lie
    // outside every root; globs fall back to the basename for those.
    for (const QString& path : explicitFiles)
    {
        if (visitedFiles.contains(path))
        {
            continue;
        }

        bool underRoot = false;
        QString relative;
        for (const QString& root : roots)
        {
            if (path == root || path.startsWith(root + QLatin1Char { '/' }))
            {
                underRoot = true;
                relative = relativePathFor(root, path);
                break;
            }
        }
        if (!underRoot)
        {
            relative = QFileInfo { path }.fileName();
        }

        if (isExcluded(path) || matchesAny(excludeGlobs, relative, false) ||
            (!includeGlobs.isEmpty() && !matchesAny(includeGlobs, relative, false)))
        {
            continue;
        }

        const auto override = overrides.constFind(path);
        if (override == overrides.constEnd() && !QFileInfo { path }.isFile())
        {
            continue;
        }

        if (cancelled())
        {
            flush();
            finish.end.reason = SuSearchEnd::Reason::Cancelled;
            finish.end.skippedFiles = skippedCount();
            return finish;
        }

        visitedFiles.insert(path);
        const bool keepGoing =
            override != overrides.constEnd() ? scanFile(path, override.value(), true) : scanDiskFile(path);
        if (cancelled())
        {
            flush();
            finish.end.reason = SuSearchEnd::Reason::Cancelled;
            finish.end.skippedFiles = skippedCount();
            return finish;
        }
        if (!keepGoing || isTruncated())
        {
            flush();
            finish.end.reason = SuSearchEnd::Reason::Completed;
            finish.end.skippedFiles = skippedCount();
            finish.end.truncated = isTruncated();
            return finish;
        }
    }

    // Buffers that have no file on disk are still part of the project. Scan them after the
    // disk tree so the result order stays deterministic.
    QStringList overridePaths = overrides.keys();
    std::sort(overridePaths.begin(), overridePaths.end());
    for (const QString& path : overridePaths)
    {
        if (visitedFiles.contains(path) || !overrides.contains(path))
        {
            continue;
        }

        bool underRoot = false;
        QString relative;
        for (const QString& root : roots)
        {
            if (path == root || path.startsWith(root + QLatin1Char { '/' }))
            {
                underRoot = true;
                relative = relativePathFor(root, path);
                break;
            }
        }
        if (!underRoot)
        {
            continue;
        }

        if (isExcluded(path) || matchesAny(excludeGlobs, relative, false) ||
            (!includeGlobs.isEmpty() && !matchesAny(includeGlobs, relative, false)))
        {
            continue;
        }

        if (cancelled())
        {
            flush();
            finish.end.reason = SuSearchEnd::Reason::Cancelled;
            finish.end.skippedFiles = skippedCount();
            return finish;
        }

        visitedFiles.insert(path);
        const bool keepGoing = scanFile(path, overrides.value(path), true);
        if (cancelled())
        {
            flush();
            finish.end.reason = SuSearchEnd::Reason::Cancelled;
            finish.end.skippedFiles = skippedCount();
            return finish;
        }
        if (!keepGoing || isTruncated())
        {
            flush();
            finish.end.reason = SuSearchEnd::Reason::Completed;
            finish.end.skippedFiles = skippedCount();
            finish.end.truncated = isTruncated();
            return finish;
        }
    }

    flush();
    finish.end.reason = SuSearchEnd::Reason::Completed;
    finish.end.skippedFiles = skippedCount();
    finish.end.truncated = isTruncated();
    return finish;
}

SuFindInFilesEngine::SuFindInFilesEngine(QObject* parent) :
    QObject { parent }
{
    qRegisterMetaType<SuFindInFilesFinish>("SuFindInFilesFinish");
}

SuFindInFilesEngine::~SuFindInFilesEngine() = default;

void SuFindInFilesEngine::requestCancel()
{
    mCancelled.store(true, std::memory_order_relaxed);
}

void SuFindInFilesEngine::resetCancel()
{
    mCancelled.store(false, std::memory_order_relaxed);
}

bool SuFindInFilesEngine::isCancelRequested() const
{
    return mCancelled.load(std::memory_order_relaxed);
}

void SuFindInFilesEngine::execute(const SuFindInFilesQuery& query)
{
    struct WorkUnit
    {
        QStringList roots;
        QStringList files;
    };

    const int workers = query.workerThreads > 0 ? query.workerThreads : qBound(1, QThread::idealThreadCount(), 4);

    QList<WorkUnit> units;
    if (!query.roots.isEmpty())
    {
        if (query.roots.size() > 1 && workers > 1)
        {
            for (const QString& root : query.roots)
            {
                units.append(WorkUnit { { root }, {} });
            }
        }
        else
        {
            units.append(WorkUnit { query.roots, {} });
        }
    }

    QStringList outsideFiles;
    for (const QString& file : query.files)
    {
        bool underRoot = false;
        for (const QString& root : query.roots)
        {
            if (isUnder(cleanPath(file), cleanPath(root)))
            {
                underRoot = true;
                break;
            }
        }
        if (!underRoot)
        {
            outsideFiles.append(file);
        }
    }
    if (!outsideFiles.isEmpty())
    {
        if (workers > 1 && outsideFiles.size() > 1)
        {
            const int chunkSize = (outsideFiles.size() + workers - 1) / workers;
            for (int start = 0; start < outsideFiles.size(); start += chunkSize)
            {
                units.append(WorkUnit { {}, outsideFiles.mid(start, chunkSize) });
            }
        }
        else if (units.isEmpty())
        {
            units.append(WorkUnit { {}, outsideFiles });
        }
        else
        {
            units.first().files = outsideFiles;
        }
    }

    SuFindInFilesScanBudget budget;
    const auto runUnit = [this, &budget](const SuFindInFilesQuery& unitQuery)
    {
        SuFindInFilesScanner scanner;
        return scanner.scan(unitQuery,
                            [this](const QList<SuSearchMatch>& batch)
        {
            emit batchReady(batch);
        }, [this]()
        {
            return mCancelled.load(std::memory_order_relaxed);
        }, &budget);
    };

    if (units.isEmpty())
    {
        SuFindInFilesQuery emptyQuery = query;
        emptyQuery.roots.clear();
        emptyQuery.files.clear();
        emit finished(runUnit(emptyQuery));
        return;
    }

    if (units.size() == 1)
    {
        SuFindInFilesQuery unitQuery = query;
        unitQuery.roots = units.first().roots;
        unitQuery.files = units.first().files;
        emit finished(runUnit(unitQuery));
        return;
    }

    QFutureSynchronizer<SuFindInFilesFinish> synchronizer;
    for (const WorkUnit& unit : units)
    {
        SuFindInFilesQuery unitQuery = query;
        unitQuery.roots = unit.roots;
        unitQuery.files = unit.files;
        unitQuery.workerThreads = 1;
        synchronizer.addFuture(QtConcurrent::run([runUnit, unitQuery]() -> SuFindInFilesFinish
        {
            return runUnit(unitQuery);
        }));
    }
    synchronizer.waitForFinished();

    SuFindInFilesFinish aggregate;
    bool failed = false;
    bool cancelled = false;
    for (const QFuture<SuFindInFilesFinish>& future : synchronizer.futures())
    {
        const SuFindInFilesFinish value = future.result();
        aggregate.filesScanned += value.filesScanned;
        if (value.end.reason == SuSearchEnd::Reason::Failed && !failed)
        {
            failed = true;
            aggregate.end.message = value.end.message;
        }
        if (value.end.reason == SuSearchEnd::Reason::Cancelled)
        {
            cancelled = true;
        }
    }

    aggregate.end.skippedFiles = budget.skipped.load(std::memory_order_relaxed);
    aggregate.end.truncated = budget.truncated.load(std::memory_order_relaxed);
    if (failed)
    {
        aggregate.end.reason = SuSearchEnd::Reason::Failed;
    }
    else if (cancelled || mCancelled.load(std::memory_order_relaxed))
    {
        aggregate.end.reason = SuSearchEnd::Reason::Cancelled;
    }
    else
    {
        aggregate.end.reason = SuSearchEnd::Reason::Completed;
    }
    emit finished(aggregate);
}

QT_END_NAMESPACE
