// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuCppIncludeUpdater.h"

#include "SuEditor.h"
#include "SuEditorService.h"
#include "SuSearchResultApplier.h"
#include "SuSearchTypes.h"
#include "SuServices.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QSet>
#include <QStringDecoder>

QT_BEGIN_NAMESPACE

namespace
{
constexpr qint64 MaximumScannedBytes { 16LL * 1024 * 1024 };

QString cleanAbsolute(const QString& path)
{
    if (path.isEmpty())
    {
        return {};
    }
    return QDir::cleanPath(QFileInfo { path }.absoluteFilePath());
}

bool isUnder(const QString& path, const QString& directory)
{
    return path == directory || path.startsWith(directory + QLatin1Char { '/' });
}

bool isHeaderName(const QString& name)
{
    static const QLatin1String suffixes[] {
        QLatin1String(".h"),   QLatin1String(".hh"),   QLatin1String(".hpp"), QLatin1String(".hxx"),
        QLatin1String(".h++"), QLatin1String(".inl"),  QLatin1String(".ipp"), QLatin1String(".tpp"),
        QLatin1String(".tcc"), QLatin1String(".h.in"),
    };
    const QString lower = name.toLower();
    for (const QLatin1String& suffix : suffixes)
    {
        if (lower.endsWith(suffix))
        {
            return true;
        }
    }
    return false;
}

bool isCppTextPath(const QString& path)
{
    const QString name = QFileInfo { path }.fileName().toLower();
    if (isHeaderName(name))
    {
        return true;
    }
    static const QLatin1String suffixes[] {
        QLatin1String(".c"),   QLatin1String(".cc"),  QLatin1String(".cpp"), QLatin1String(".cxx"),
        QLatin1String(".c++"), QLatin1String(".m"),   QLatin1String(".mm"),  QLatin1String(".cu"),
        QLatin1String(".cuh"),
    };
    for (const QLatin1String& suffix : suffixes)
    {
        if (name.endsWith(suffix))
        {
            return true;
        }
    }
    return false;
}

bool isFixedIgnoredDirectory(const QString& name)
{
    return name == QLatin1String { ".git" } || name == QLatin1String { ".cache" }
        || name == QLatin1String { ".gusu" };
}

bool readText(const QString& path, QString* text)
{
    QFile file { path };
    if (!file.open(QIODevice::ReadOnly) || file.size() > MaximumScannedBytes)
    {
        return false;
    }

    QStringDecoder decoder { QStringDecoder::Utf8 };
    QString value = decoder.decode(file.readAll());
    if (decoder.hasError())
    {
        return false;
    }
    if (value.startsWith(QChar { 0xFEFF }))
    {
        value.remove(0, 1);
    }
    *text = value;
    return true;
}

void appendCandidateRoot(QStringList* roots, const QString& directory)
{
    const QString clean = cleanAbsolute(directory);
    if (!clean.isEmpty() && !roots->contains(clean))
    {
        roots->append(clean);
    }
}

QStringList candidateRootsFor(const QString& includingFile, const QStringList& projectRoots)
{
    QStringList roots;
    appendCandidateRoot(&roots, QFileInfo { includingFile }.absolutePath());
    for (const QString& projectRoot : projectRoots)
    {
        // Another open project with a same-named header must not make this file look ambiguous.
        // Only roots that actually contain the including file can participate in its include
        // lookup.
        if (!isUnder(includingFile, projectRoot))
        {
            continue;
        }
        appendCandidateRoot(&roots, projectRoot);
        QDir directory = QFileInfo { includingFile }.absoluteDir();
        for (;;)
        {
            appendCandidateRoot(&roots, directory.absolutePath());
            if (QDir::cleanPath(directory.absolutePath()) == QDir::cleanPath(projectRoot) || !directory.cdUp())
            {
                break;
            }
        }
    }
    return roots;
}

bool includeTargetsOldHeader(const QString& rawPath,
                             const QString& includingFile,
                             const QStringList& projectRoots,
                             const QString& oldHeader,
                             const QString& oldName)
{
    const QString normalizedRaw = QDir::fromNativeSeparators(rawPath);
    const int separator = qMax(normalizedRaw.lastIndexOf(QLatin1Char { '/' }),
                               normalizedRaw.lastIndexOf(QLatin1Char { '\\' }));
    if (normalizedRaw.mid(separator + 1) != oldName)
    {
        return false;
    }

    if (QDir::isAbsolutePath(normalizedRaw))
    {
        return cleanAbsolute(normalizedRaw) == oldHeader;
    }

    bool resolvedOther = false;
    const QStringList roots = candidateRootsFor(includingFile, projectRoots);
    for (const QString& root : roots)
    {
        const QString candidate = cleanAbsolute(QDir { root }.filePath(normalizedRaw));
        if (candidate == oldHeader)
        {
            return true;
        }
        if (QFileInfo::exists(candidate))
        {
            resolvedOther = true;
        }
    }
    if (resolvedOther)
    {
        return false;
    }

    const QString includePath = QDir::cleanPath(normalizedRaw);
    for (const QString& projectRoot : projectRoots)
    {
        if (!isUnder(oldHeader, projectRoot))
        {
            continue;
        }
        const QString relativeOld = QDir { projectRoot }.relativeFilePath(oldHeader);
        if (relativeOld == includePath || relativeOld.endsWith(QLatin1Char { '/' } + includePath))
        {
            return true;
        }
    }
    return false;
}

void collectMatches(const QString& path,
                    const QString& text,
                    const QStringList& projectRoots,
                    const QString& oldHeader,
                    const QString& oldName,
                    QList<SuSearchMatch>* matches)
{
    int lineNumber = 0;
    int offset = 0;
    while (offset <= text.size())
    {
        const int newline = text.indexOf(QLatin1Char { '\n' }, offset);
        const int lineEnd = newline < 0 ? text.size() : newline;
        QString line = text.mid(offset, lineEnd - offset);
        if (line.endsWith(QLatin1Char { '\r' }))
        {
            line.chop(1);
        }

        int index = 0;
        while (index < line.size() && (line.at(index) == QLatin1Char { ' ' } || line.at(index) == QLatin1Char { '\t' }))
        {
            ++index;
        }
        if (index < line.size() && line.at(index) == QLatin1Char { '#' })
        {
            ++index;
            while (index < line.size()
                   && (line.at(index) == QLatin1Char { ' ' } || line.at(index) == QLatin1Char { '\t' }))
            {
                ++index;
            }
            const int directiveStart = index;
            while (index < line.size()
                   && (line.at(index).isLetterOrNumber() || line.at(index) == QLatin1Char { '_' }))
            {
                ++index;
            }
            const QString directive = line.mid(directiveStart, index - directiveStart);
            if (directive == QLatin1String { "include" } || directive == QLatin1String { "include_next" })
            {
                while (index < line.size()
                       && (line.at(index) == QLatin1Char { ' ' } || line.at(index) == QLatin1Char { '\t' }))
                {
                    ++index;
                }
                if (index < line.size()
                    && (line.at(index) == QLatin1Char { '"' } || line.at(index) == QLatin1Char { '<' }))
                {
                    const QChar closing = line.at(index) == QLatin1Char { '"' } ? QLatin1Char { '"' }
                                                                                 : QLatin1Char { '>' };
                    const int pathStart = index + 1;
                    const int pathEnd = line.indexOf(closing, pathStart);
                    if (pathEnd > pathStart)
                    {
                        const QString rawPath = line.mid(pathStart, pathEnd - pathStart);
                        if (rawPath.endsWith(oldName)
                            && includeTargetsOldHeader(rawPath, path, projectRoots, oldHeader, oldName))
                        {
                            SuSearchMatch match;
                            match.path = path;
                            match.range.start = { lineNumber, int(pathEnd - oldName.size()) };
                            match.range.end = { lineNumber, pathEnd };
                            match.lineText = line;
                            matches->append(match);
                        }
                    }
                }
            }
        }

        if (newline < 0)
        {
            break;
        }
        offset = newline + 1;
        ++lineNumber;
    }
}
} // namespace

bool SuCppIncludeUpdater::isHeaderPath(const QString& path)
{
    return isHeaderName(QFileInfo { path }.fileName());
}

SuCppIncludeUpdateResult SuCppIncludeUpdater::rewriteHeader(const QStringList& projectRoots,
                                                            const QStringList& excludedDirectories,
                                                            const QString& oldHeaderPath,
                                                            const QString& newHeaderPath)
{
    SuCppIncludeUpdateResult result;
    const QString oldHeader = cleanAbsolute(oldHeaderPath);
    const QString newHeader = cleanAbsolute(newHeaderPath);
    const QString oldName = QFileInfo { oldHeader }.fileName();
    const QString newName = QFileInfo { newHeader }.fileName();
    if (oldHeader.isEmpty() || newHeader.isEmpty() || oldName.isEmpty() || newName.isEmpty() || oldName == newName
        || !isHeaderName(oldName) || !isHeaderName(newName))
    {
        return result;
    }
    if (QFileInfo { oldHeader }.absolutePath() != QFileInfo { newHeader }.absolutePath())
    {
        return result;
    }

    QStringList roots;
    for (const QString& projectRoot : projectRoots)
    {
        appendCandidateRoot(&roots, projectRoot);
    }
    QStringList excluded;
    for (const QString& directory : excludedDirectories)
    {
        appendCandidateRoot(&excluded, directory);
    }

    auto* editors = SuServices::get<SuEditorService>();
    QList<SuSearchMatch> matches;
    QSet<QString> visitedDirectories;
    QSet<QString> visitedFiles;
    for (const QString& root : roots)
    {
        if (!QFileInfo { root }.isDir())
        {
            continue;
        }
        QStringList pending { root };
        while (!pending.isEmpty())
        {
            const QString directory = pending.takeLast();
            if (visitedDirectories.contains(directory))
            {
                continue;
            }
            visitedDirectories.insert(directory);

            const QFileInfoList entries = QDir { directory }.entryInfoList(
                QDir::Dirs | QDir::Files | QDir::NoSymLinks | QDir::NoDotAndDotDot, QDir::Name);
            for (const QFileInfo& entry : entries)
            {
                const QString absolute = cleanAbsolute(entry.absoluteFilePath());
                if (entry.isDir())
                {
                    if (isFixedIgnoredDirectory(entry.fileName()))
                    {
                        continue;
                    }
                    bool skipped = false;
                    for (const QString& excludedDirectory : excluded)
                    {
                        if (isUnder(absolute, excludedDirectory))
                        {
                            skipped = true;
                            break;
                        }
                    }
                    if (!skipped)
                    {
                        pending.append(absolute);
                    }
                    continue;
                }
                if (!entry.isFile() || !isCppTextPath(absolute) || visitedFiles.contains(absolute))
                {
                    continue;
                }
                visitedFiles.insert(absolute);

                QString text;
                if (auto* editor = editors ? editors->editorForFile(absolute) : nullptr)
                {
                    text = editor->text();
                }
                else if (!readText(absolute, &text))
                {
                    continue;
                }
                if (text.startsWith(QChar { 0xFEFF }))
                {
                    text.remove(0, 1);
                }
                collectMatches(absolute, text, roots, oldHeader, oldName, &matches);
            }
        }
    }

    if (matches.isEmpty())
    {
        return result;
    }

    const SuSearchApplyResult applied = SuSearchResultApplier::apply(matches, newName, false);
    result.filesChanged = applied.filesChanged;
    result.includesChanged = applied.editsApplied;
    result.failures = applied.failures;
    return result;
}

QT_END_NAMESPACE
