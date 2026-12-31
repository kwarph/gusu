// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// SuFindInFilesScanner: literal matching/options, globs, fixed ignores, encoding/binary/size
// rules, buffer overrides, batching, caps and cancellation. The scanner is synchronous, so the
// test needs no worker thread and no event-loop waits.

#include "SuFindInFilesEngine.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMutex>
#include <QTemporaryDir>
#include <QTextStream>

namespace
{
int failures = 0;

void check(bool condition, const QString& message)
{
    QTextStream stream { condition ? stdout : stderr };
    stream << (condition ? "ok: " : "FAIL: ") << message << '\n';
    if (!condition)
    {
        ++failures;
    }
}

bool writeFile(const QString& path, const QByteArray& contents)
{
    QDir {}.mkpath(QFileInfo { path }.absolutePath());
    QFile file { path };
    if (!file.open(QIODevice::WriteOnly))
    {
        return false;
    }
    return file.write(contents) == contents.size();
}

QString pathOf(const QString& root, const QString& relative)
{
    return QDir::cleanPath(QDir { root }.filePath(relative));
}

struct ScanResult
{
    QList<SuSearchMatch> matches;
    SuFindInFilesFinish finish;
};

ScanResult run(const SuFindInFilesQuery& query, const bool* cancelAfterFirstBatch = nullptr)
{
    ScanResult result;
    bool cancelled = false;
    result.finish = SuFindInFilesScanner {}.scan(query,
                                                 [&](const QList<SuSearchMatch>& batch)
    {
        result.matches += batch;
        if (cancelAfterFirstBatch && *cancelAfterFirstBatch)
        {
            cancelled = true;
        }
    }, [&]()
    {
        return cancelled;
    });
    return result;
}

const SuSearchMatch* findMatch(const QList<SuSearchMatch>& matches, const QString& relativePath, int line)
{
    for (const SuSearchMatch& match : matches)
    {
        if (match.path.endsWith(relativePath) && match.range.start.line == line)
        {
            return &match;
        }
    }
    return nullptr;
}

int countPath(const QList<SuSearchMatch>& matches, const QString& relativePath)
{
    int count = 0;
    for (const SuSearchMatch& match : matches)
    {
        if (match.path.endsWith(relativePath))
        {
            ++count;
        }
    }
    return count;
}
} // namespace

int main(int argc, char** argv)
{
    QCoreApplication app { argc, argv };
    QCoreApplication::setApplicationName(QStringLiteral("gusu-find-in-files-engine-test"));

    QTemporaryDir temporary;
    if (!temporary.isValid())
    {
        QTextStream { stderr } << "FAIL: cannot create a temporary directory\n";
        return 1;
    }
    const QString root = temporary.path();
    const QString src = pathOf(root, QStringLiteral("src"));

    check(writeFile(pathOf(root, QStringLiteral("src/a.cpp")), QByteArray { "TODO first\nint todo = 0;\n// TODOs\n" }),
          QStringLiteral("a.cpp is written"));
    check(writeFile(pathOf(root, QStringLiteral("src/b.hpp")), QByteArray { "void TODO();\nint _TODO_ = 1;\n" }),
          QStringLiteral("b.hpp is written"));
    check(writeFile(pathOf(root, QStringLiteral("other.txt")), QByteArray { "alpha\nTODO\n" }),
          QStringLiteral("other.txt is written"));
    check(writeFile(pathOf(root, QStringLiteral("build/generated.cpp")), QByteArray { "TODO generated\n" }),
          QStringLiteral("the build output is written"));
    check(writeFile(pathOf(root, QStringLiteral(".git/config")), QByteArray { "TODO git\n" }),
          QStringLiteral("the git directory is written"));
    check(writeFile(pathOf(root, QStringLiteral(".cache/x.cpp")), QByteArray { "TODO cache\n" }),
          QStringLiteral("the cache directory is written"));
    check(writeFile(pathOf(root, QStringLiteral(".gusu/y.cpp")), QByteArray { "TODO gusu\n" }),
          QStringLiteral("the gusu directory is written"));
    check(writeFile(pathOf(root, QStringLiteral("notes/binary.bin")), QByteArray { "TODO\0hidden", 12 }),
          QStringLiteral("the binary fixture is written"));
    check(writeFile(pathOf(root, QStringLiteral("notes/invalid.txt")),
                    QByteArray { "TODO " } + QByteArray(1, char(0xFF)) + QByteArray { "\n" }),
          QStringLiteral("the invalid UTF-8 fixture is written"));
    check(writeFile(pathOf(root, QStringLiteral("notes/large.txt")), QByteArray(64, 'x') + QByteArray { "TODO\n" }),
          QStringLiteral("the large fixture is written"));
    check(writeFile(pathOf(root, QStringLiteral("notes/bom.txt")),
                    QByteArray { "\xEF\xBB\xBF" } + QByteArray { "TODO\n" }),
          QStringLiteral("the BOM fixture is written"));
    check(writeFile(pathOf(root, QStringLiteral("notes/crlf.txt")), QByteArray { "head\r\nTODO\r\n" }),
          QStringLiteral("the CRLF fixture is written"));
    check(writeFile(pathOf(root, QStringLiteral("notes/other.cpp")), QByteArray { "TODO\n" }),
          QStringLiteral("other.cpp is written"));
    check(writeFile(pathOf(root, QStringLiteral("notes/gbk.txt")),
                    QByteArray::fromHex("d6d0cec4") + QByteArray { " TODO\n" }),
          QStringLiteral("the GBK fixture is written"));
    check(writeFile(pathOf(root, QStringLiteral("src/override.cpp")), QByteArray { "old\n" }),
          QStringLiteral("the override fixture is written"));

    SuFindInFilesQuery query;
    query.pattern = QStringLiteral("TODO");
    query.roots = { root };
    query.excludeGlobs = { QStringLiteral("build/") };
    query.maxFileBytes = 64;

    const ScanResult base = run(query);

    // A path encoding supplied by the controller decodes a legacy file the UTF-8 default skips.
    SuFindInFilesQuery gbkQuery = query;
    gbkQuery.roots = { pathOf(root, QStringLiteral("notes")) };
    gbkQuery.includeGlobs = { QStringLiteral("gbk.txt") };
    gbkQuery.maxFileBytes = 1024;
    gbkQuery.pattern = QString::fromUtf8("中文");
    gbkQuery.encodingForPath = [](const QString&)
    {
        return QStringLiteral("GBK");
    };
    const ScanResult gbk = run(gbkQuery);
    check(gbk.matches.size() == 1 && gbk.matches.first().lineText == QString::fromUtf8("中文 TODO") &&
              gbk.matches.first().range.start.line == 0,
          QStringLiteral("the injected path encoding decodes a GBK file for the search"));
    gbkQuery.encodingForPath = {};
    const ScanResult gbkAsUtf8 = run(gbkQuery);
    check(gbkAsUtf8.matches.isEmpty() && gbkAsUtf8.finish.end.skippedFiles == 1,
          QStringLiteral("without the resolver the GBK file is still skipped as invalid UTF-8"));
    check(base.finish.end.reason == SuSearchEnd::Reason::Completed, QStringLiteral("the base search completes"));
    check(base.matches.size() == 9, QStringLiteral("the base search finds 9 matches: %1").arg(base.matches.size()));
    check(
        base.finish.end.skippedFiles == 4,
        QStringLiteral("binary, invalid UTF-8 and oversized files are skipped: %1").arg(base.finish.end.skippedFiles));
    check(countPath(base.matches, QStringLiteral("src/a.cpp")) == 3,
          QStringLiteral("a.cpp contributes three substring hits"));
    check(countPath(base.matches, QStringLiteral("src/b.hpp")) == 2,
          QStringLiteral("b.hpp contributes two substring hits"));
    check(countPath(base.matches, QStringLiteral("build/generated.cpp")) == 0,
          QStringLiteral("the excluded build directory is not searched"));
    check(countPath(base.matches, QStringLiteral(".git/config")) == 0 &&
              countPath(base.matches, QStringLiteral(".cache/x.cpp")) == 0 &&
              countPath(base.matches, QStringLiteral(".gusu/y.cpp")) == 0,
          QStringLiteral("the fixed ignores are not searched"));
    check(countPath(base.matches, QStringLiteral("notes/binary.bin")) == 0 &&
              countPath(base.matches, QStringLiteral("notes/invalid.txt")) == 0 &&
              countPath(base.matches, QStringLiteral("notes/large.txt")) == 0,
          QStringLiteral("skipped files contribute no matches"));
    check(countPath(base.matches, QStringLiteral("notes/bom.txt")) == 1,
          QStringLiteral("a UTF-8 BOM does not hide a match"));
    check(countPath(base.matches, QStringLiteral("notes/crlf.txt")) == 1, QStringLiteral("CRLF files are searched"));
    check(countPath(base.matches, QStringLiteral("src/override.cpp")) == 0,
          QStringLiteral("without an override the disk text is searched"));

    const SuSearchMatch* crlf = findMatch(base.matches, QStringLiteral("notes/crlf.txt"), 1);
    check(crlf && crlf->lineText == QStringLiteral("TODO") && crlf->range.start.character == 0 &&
              crlf->range.end.character == 4,
          QStringLiteral("CRLF line text and the half-open range are correct"));
    const SuSearchMatch* bom = findMatch(base.matches, QStringLiteral("notes/bom.txt"), 0);
    check(bom && bom->lineText == QStringLiteral("TODO") && bom->range.start.character == 0,
          QStringLiteral("the BOM is stripped before offsets are computed"));
    check(crlf && crlf->displayPath.isEmpty(), QStringLiteral("the scanner leaves display paths to the controller"));

    // Buffer overrides replace the disk text and can add a file the disk does not hold.
    SuFindInFilesQuery overrideQuery = query;
    overrideQuery.bufferOverrides.insert(pathOf(root, QStringLiteral("src/override.cpp")),
                                         QStringLiteral("TODO from buffer\n"));
    overrideQuery.bufferOverrides.insert(pathOf(root, QStringLiteral("src/new.cpp")),
                                         QStringLiteral("int TODO = 1;\n"));
    const ScanResult overridden = run(overrideQuery);
    check(countPath(overridden.matches, QStringLiteral("src/override.cpp")) == 1,
          QStringLiteral("a modified buffer replaces the disk text"));
    check(countPath(overridden.matches, QStringLiteral("src/new.cpp")) == 1,
          QStringLiteral("an unsaved file with a path is searched"));
    check(overridden.matches.size() == base.matches.size() + 2,
          QStringLiteral("the overrides add exactly two matches: %1 vs %2")
              .arg(overridden.matches.size())
              .arg(base.matches.size()));

    // Options.
    SuFindInFilesQuery caseQuery = query;
    caseQuery.caseSensitive = true;
    const ScanResult caseSensitive = run(caseQuery);
    check(caseSensitive.matches.size() == 8,
          QStringLiteral("case-sensitive matching drops the lowercase hit: %1").arg(caseSensitive.matches.size()));
    check(countPath(caseSensitive.matches, QStringLiteral("src/a.cpp")) == 2,
          QStringLiteral("case-sensitive a.cpp keeps the two uppercase hits"));

    SuFindInFilesQuery wordQuery = query;
    wordQuery.wholeWords = true;
    const ScanResult wholeWords = run(wordQuery);
    check(wholeWords.matches.size() == 7,
          QStringLiteral("whole-word matching drops TODOs and _TODO_: %1").arg(wholeWords.matches.size()));
    check(countPath(wholeWords.matches, QStringLiteral("src/b.hpp")) == 1,
          QStringLiteral("_TODO_ is not a whole word"));

    // Globs.
    SuFindInFilesQuery includeQuery = query;
    includeQuery.includeGlobs = { QStringLiteral("*.cpp") };
    const ScanResult includeCpp = run(includeQuery);
    check(includeCpp.matches.size() == 4,
          QStringLiteral("the *.cpp include keeps only cpp files: %1").arg(includeCpp.matches.size()));
    check(countPath(includeCpp.matches, QStringLiteral("src/a.cpp")) == 3 &&
              countPath(includeCpp.matches, QStringLiteral("notes/other.cpp")) == 1,
          QStringLiteral("include globs match basenames at any depth"));
    check(countPath(includeCpp.matches, QStringLiteral("src/b.hpp")) == 0,
          QStringLiteral("the hpp file is excluded by the include glob"));

    SuFindInFilesQuery pathQuery = query;
    pathQuery.includeGlobs = { QStringLiteral("src/**") };
    const ScanResult includeSrc = run(pathQuery);
    check(includeSrc.matches.size() == 5,
          QStringLiteral("src/** keeps the source directory: %1").arg(includeSrc.matches.size()));
    check(countPath(includeSrc.matches, QStringLiteral("notes/other.cpp")) == 0,
          QStringLiteral("a path include is rooted at the project"));

    SuFindInFilesQuery excludeQuery = query;
    excludeQuery.excludeGlobs = { QStringLiteral("build/"), QStringLiteral("*.hpp") };
    const ScanResult excluded = run(excludeQuery);
    check(countPath(excluded.matches, QStringLiteral("src/b.hpp")) == 0,
          QStringLiteral("an exclude glob removes the hpp file"));
    check(countPath(excluded.matches, QStringLiteral("build/generated.cpp")) == 0,
          QStringLiteral("the build directory stays excluded"));

    // Match cap and cancellation.
    SuFindInFilesQuery capQuery = query;
    capQuery.maxMatches = 2;
    const ScanResult capped = run(capQuery);
    check(capped.matches.size() == 2 && capped.finish.end.truncated,
          QStringLiteral("the match cap stops the scan and marks the result truncated"));

    SuFindInFilesQuery cancelQuery = query;
    cancelQuery.batchSize = 1;
    const bool cancelAfterFirstBatch = true;
    const ScanResult cancelled = run(cancelQuery, &cancelAfterFirstBatch);
    check(cancelled.finish.end.reason == SuSearchEnd::Reason::Cancelled,
          QStringLiteral("the scanner reports cancellation"));
    check(cancelled.matches.size() == 1, QStringLiteral("the batch found before cancellation is kept"));

    // Invalid requests fail without scanning.
    SuFindInFilesQuery emptyQuery = query;
    emptyQuery.pattern.clear();
    check(run(emptyQuery).finish.end.reason == SuSearchEnd::Reason::Failed,
          QStringLiteral("an empty pattern is rejected"));

    SuFindInFilesQuery regexQuery = query;
    regexQuery.regex = true;
    regexQuery.caseSensitive = true;
    regexQuery.pattern = QStringLiteral("T[A-Z]+");
    const ScanResult regexMatches = run(regexQuery);
    check(regexMatches.finish.end.reason == SuSearchEnd::Reason::Completed,
          QStringLiteral("a valid regular expression completes"));
    check(regexMatches.matches.size() == 8,
          QStringLiteral("the regex matches the uppercase TODOs: %1").arg(regexMatches.matches.size()));
    check(countPath(regexMatches.matches, QStringLiteral("notes/crlf.txt")) == 1,
          QStringLiteral("the regex is applied per line like the literal search"));
    const SuSearchMatch* regexFirst = findMatch(regexMatches.matches, QStringLiteral("src/a.cpp"), 0);
    check(regexFirst && regexFirst->range.start.character == 0 && regexFirst->range.end.character == 4,
          QStringLiteral("a regex match carries the captured range"));
    check(regexFirst && regexFirst->captures.size() == 1 && regexFirst->captures.first() == QStringLiteral("TODO"),
          QStringLiteral("a regex without capture groups still records the whole match"));

    SuFindInFilesQuery captureQuery = query;
    captureQuery.regex = true;
    captureQuery.caseSensitive = true;
    captureQuery.pattern = QStringLiteral("(T)([A-Z]+)");
    const ScanResult captures = run(captureQuery);
    const SuSearchMatch* captured = findMatch(captures.matches, QStringLiteral("src/a.cpp"), 0);
    check(captured && captured->captures.size() == 3 && captured->captures.at(0) == QStringLiteral("TODO") &&
              captured->captures.at(1) == QStringLiteral("T") && captured->captures.at(2) == QStringLiteral("ODO"),
          QStringLiteral("regex capture groups are carried by the match"));

    SuFindInFilesQuery regexWordQuery = regexQuery;
    regexWordQuery.wholeWords = true;
    check(run(regexWordQuery).matches.size() == 6, QStringLiteral("whole-word applies to a regex match's boundaries"));

    SuFindInFilesQuery zeroLengthQuery = query;
    zeroLengthQuery.regex = true;
    zeroLengthQuery.pattern = QStringLiteral("^");
    const ScanResult zeroLength = run(zeroLengthQuery);
    check(zeroLength.finish.end.reason == SuSearchEnd::Reason::Completed && zeroLength.matches.isEmpty(),
          QStringLiteral("zero-length regex matches are skipped without looping"));

    SuFindInFilesQuery badRegexQuery = query;
    badRegexQuery.regex = true;
    badRegexQuery.pattern = QStringLiteral("(");
    check(run(badRegexQuery).finish.end.reason == SuSearchEnd::Reason::Failed,
          QStringLiteral("an invalid regular expression is reported as a failure"));

    SuFindInFilesQuery badGlobQuery = query;
    badGlobQuery.includeGlobs = { QStringLiteral("/") };
    check(run(badGlobQuery).finish.end.reason == SuSearchEnd::Reason::Failed,
          QStringLiteral("an invalid glob is reported as a failure"));

    // Build directories from project settings are excluded by exact path.
    check(writeFile(pathOf(root, QStringLiteral("generated-out/conf.cpp")), QByteArray { "TODO generated\n" }),
          QStringLiteral("the generated-output fixture is written"));
    SuFindInFilesQuery buildDirQuery = query;
    buildDirQuery.excludedDirectories = { pathOf(root, QStringLiteral("generated-out")) };
    check(countPath(run(buildDirQuery).matches, QStringLiteral("generated-out/conf.cpp")) == 0,
          QStringLiteral("an exact excluded directory is not traversed"));

    // Exact-file scopes: selected resources and open editors, possibly outside every root.
    const QString outsidePath = pathOf(root, QStringLiteral("outside/only.txt"));
    check(writeFile(outsidePath, QByteArray { "TODO outside\n" }), QStringLiteral("the outside file is written"));
    SuFindInFilesQuery fileQuery = query;
    fileQuery.roots.clear();
    fileQuery.files = { outsidePath };
    const ScanResult fileOnly = run(fileQuery);
    check(fileOnly.matches.size() == 1 && fileOnly.matches.first().path == outsidePath,
          QStringLiteral("an exact file outside every root is searched"));
    check(countPath(fileOnly.matches, QStringLiteral("outside/only.txt")) == 1,
          QStringLiteral("the exact-file result points at the requested file"));
    check(fileOnly.finish.end.reason == SuSearchEnd::Reason::Completed,
          QStringLiteral("an exact-file-only search completes"));

    SuFindInFilesQuery exactSourceQuery = query;
    exactSourceQuery.roots.clear();
    exactSourceQuery.files = { pathOf(root, QStringLiteral("src/a.cpp")) };
    const ScanResult exactSource = run(exactSourceQuery);
    check(exactSource.matches.size() == 3,
          QStringLiteral("an exact file inside a project is searched without traversing it"));

    // The engine runs independent roots on worker threads and merges their batches.
    const QString parallelA = pathOf(root, QStringLiteral("parallel-a"));
    const QString parallelB = pathOf(root, QStringLiteral("parallel-b"));
    check(writeFile(pathOf(parallelA, QStringLiteral("a.txt")), QByteArray { "TODO parallel a\n" }),
          QStringLiteral("the first parallel root is written"));
    check(writeFile(pathOf(parallelB, QStringLiteral("b.txt")), QByteArray { "TODO parallel b\n" }),
          QStringLiteral("the second parallel root is written"));
    SuFindInFilesQuery parallelQuery;
    parallelQuery.pattern = QStringLiteral("TODO");
    parallelQuery.roots = { parallelA, parallelB };
    parallelQuery.maxFileBytes = 64;
    parallelQuery.workerThreads = 2;

    QList<SuSearchMatch> parallelMatches;
    SuFindInFilesFinish parallelFinish;
    QMutex parallelMutex;
    SuFindInFilesEngine parallelEngine;
    QObject::connect(&parallelEngine, &SuFindInFilesEngine::batchReady, &parallelEngine,
                     [&parallelMatches, &parallelMutex](const QList<SuSearchMatch>& batch)
    {
        const QMutexLocker locker { &parallelMutex };
        parallelMatches += batch;
    }, Qt::DirectConnection);
    QObject::connect(&parallelEngine, &SuFindInFilesEngine::finished, &parallelEngine,
                     [&parallelFinish](const SuFindInFilesFinish& finish)
    {
        parallelFinish = finish;
    }, Qt::DirectConnection);
    parallelEngine.execute(parallelQuery);
    check(parallelFinish.end.reason == SuSearchEnd::Reason::Completed, QStringLiteral("a parallel search completes"));
    check(parallelMatches.size() == 2,
          QStringLiteral("both parallel roots contribute one match: %1").arg(parallelMatches.size()));
    check(countPath(parallelMatches, QStringLiteral("parallel-a/a.txt")) == 1 &&
              countPath(parallelMatches, QStringLiteral("parallel-b/b.txt")) == 1,
          QStringLiteral("the parallel batches cover both roots"));

    // The root itself may be a file path; the scanner quietly skips it.
    SuFindInFilesQuery missingRootQuery = query;
    missingRootQuery.roots = { pathOf(root, QStringLiteral("does-not-exist")) };
    const ScanResult missing = run(missingRootQuery);
    check(missing.finish.end.reason == SuSearchEnd::Reason::Completed && missing.matches.isEmpty(),
          QStringLiteral("a missing root produces an empty completed result"));

    // The raw-byte prefilter must not drop a case-insensitive match that only exists after
    // decoding: the Kelvin sign (U+212A) case-folds to ASCII 'k'.
    QTemporaryDir unicodeTemporary;
    if (!unicodeTemporary.isValid())
    {
        QTextStream { stderr } << "FAIL: cannot create a temporary directory for Unicode\n";
        return 1;
    }
    const QString unicodeRoot = unicodeTemporary.path();
    check(writeFile(pathOf(unicodeRoot, QStringLiteral("kelvin.txt")),
                    QByteArray { "value \xE2\x84\xAA\n" }),
          QStringLiteral("the Kelvin-sign fixture is written"));
    check(writeFile(pathOf(unicodeRoot, QStringLiteral("accent.txt")),
                    QByteArray { "caf\xC3\xA9 zeta\n" }),
          QStringLiteral("the accented fixture is written"));
    SuFindInFilesQuery kelvinQuery;
    kelvinQuery.pattern = QStringLiteral("k");
    kelvinQuery.roots = { unicodeRoot };
    const ScanResult kelvin = run(kelvinQuery);
    check(kelvin.matches.size() == 1 && kelvin.matches.first().path.endsWith(QStringLiteral("kelvin.txt")),
          QStringLiteral("a Unicode code point that case-folds to an ASCII letter is still found"));
    SuFindInFilesQuery accentQuery;
    accentQuery.pattern = QStringLiteral("ZETA");
    accentQuery.roots = { unicodeRoot };
    const ScanResult accent = run(accentQuery);
    check(accent.matches.size() == 1 && accent.matches.first().path.endsWith(QStringLiteral("accent.txt")),
          QStringLiteral("a file with bytes above 0x7F still takes the decoding path"));

    return failures == 0 ? 0 : 1;
}
