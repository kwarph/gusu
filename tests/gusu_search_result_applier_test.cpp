// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// SuSearchResultApplier: the shared Rename/Replace rewrite. Closed files keep BOM and CRLF,
// stale ranges are refused (atomic) or skipped (best effort), captures expand, and an aborted
// atomic pass leaves every file untouched.

#include "SuSearchResultApplier.h"

#include <QApplication>
#include <QDir>
#include <QFile>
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

bool writeBytes(const QString& path, const QByteArray& bytes)
{
    QDir {}.mkpath(QFileInfo { path }.absolutePath());
    QFile file { path };
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
    {
        return false;
    }
    return file.write(bytes) == bytes.size();
}

QByteArray readBytes(const QString& path)
{
    QFile file { path };
    if (!file.open(QIODevice::ReadOnly))
    {
        return {};
    }
    return file.readAll();
}

SuSearchMatch match(const QString& path, int line, int start, int length, const QString& lineText)
{
    SuSearchMatch value;
    value.path = path;
    value.range = { { line, start }, { line, start + length } };
    value.lineText = lineText;
    return value;
}
} // namespace

int main(int argc, char** argv)
{
    QApplication app { argc, argv };
    QCoreApplication::setApplicationName(QStringLiteral("gusu-search-result-applier-test"));

    QTemporaryDir directory;
    if (!directory.isValid())
    {
        QTextStream { stderr } << "FAIL: cannot create a temporary directory\n";
        return 1;
    }

    const QString path = QDir { directory.path() }.filePath(QStringLiteral("sample.txt"));
    const QByteArray original { QByteArray::fromHex("efbbbf") + "alpha TODO\r\nbeta TODO\r\n" };
    check(writeBytes(path, original), QStringLiteral("the replace fixture is written"));

    const QList<SuSearchMatch> matches {
        match(path, 0, 6, 4, QStringLiteral("alpha TODO")),
        match(path, 1, 5, 4, QStringLiteral("beta TODO")),
    };

    const SuSearchApplyResult replaced = SuSearchResultApplier::apply(matches, QStringLiteral("DONE"), false);
    check(replaced.editsApplied == 2 && replaced.filesChanged == 1,
          QStringLiteral("both matches are replaced in one file"));
    check(!replaced.aborted && replaced.editsSkipped == 0 && replaced.filesSkipped == 0,
          QStringLiteral("a clean best-effort replacement skips nothing"));
    check(readBytes(path) == QByteArray::fromHex("efbbbf") + "alpha DONE\r\nbeta DONE\r\n",
          QStringLiteral("replacement keeps the BOM and CRLF"));

    // Best effort: the old ranges no longer match the current text; they are skipped.
    const SuSearchApplyResult stale = SuSearchResultApplier::apply(matches, QStringLiteral("NOPE"), false);
    check(stale.editsApplied == 0 && stale.filesChanged == 0 && stale.editsSkipped == 2,
          QStringLiteral("best effort skips stale ranges instead of corrupting the file"));
    check(readBytes(path) == QByteArray::fromHex("efbbbf") + "alpha DONE\r\nbeta DONE\r\n",
          QStringLiteral("a best-effort skip leaves the file unchanged"));

    // Atomic (rename): one stale range refuses the whole operation before any write.
    check(writeBytes(path, QByteArray { "alpha TODO\n" }), QStringLiteral("the atomic fixture is written"));
    QList<SuSearchMatch> mixed {
        match(path, 0, 0, 5, QStringLiteral("alpha TODO")),
        match(path, 0, 6, 4, QStringLiteral("alpha TODO")),
    };
    mixed[1].range.start.character = 999; // stale column: resolves on the line, expected fails
    const SuSearchApplyResult aborted = SuSearchResultApplier::apply(mixed, QStringLiteral("X"), true);
    check(aborted.aborted, QStringLiteral("an atomic pass aborts on a stale match"));
    check(aborted.editsApplied == 0 && readBytes(path) == QByteArray { "alpha TODO\n" },
          QStringLiteral("an aborted rename changes nothing"));

    // Atomic succeeds when every range matches.
    const SuSearchApplyResult renamed = SuSearchResultApplier::apply(
        { match(path, 0, 6, 4, QStringLiteral("alpha TODO")) }, QStringLiteral("DONE"), true);
    check(!renamed.aborted && renamed.editsApplied == 1, QStringLiteral("a clean atomic pass applies"));
    check(readBytes(path) == QByteArray { "alpha DONE\n" }, QStringLiteral("the atomic pass rewrites the hit"));

    // An empty replacement is a deletion.
    check(writeBytes(path, QByteArray { "one TWO three\n" }), QStringLiteral("the deletion fixture is written"));
    const SuSearchApplyResult deleted =
        SuSearchResultApplier::apply({ match(path, 0, 4, 3, QStringLiteral("one TWO three")) }, QString {}, false);
    check(deleted.editsApplied == 1, QStringLiteral("an empty replacement deletes the match"));
    check(readBytes(path) == QByteArray { "one  three\n" }, QStringLiteral("deletion removes only the matched text"));

    // Regex capture expansion: $1/$2 and \1, with literal text kept.
    check(writeBytes(path, QByteArray { "alpha TODO\n" }), QStringLiteral("the capture fixture is written"));
    SuSearchMatch captured = match(path, 0, 6, 4, QStringLiteral("alpha TODO"));
    captured.captures = { QStringLiteral("TODO"), QStringLiteral("TO"), QStringLiteral("DO") };
    check(SuSearchResultApplier::apply({ captured }, QStringLiteral("$2-$1"), false).editsApplied == 1,
          QStringLiteral("a regex match replaces once"));
    check(readBytes(path) == QByteArray { "alpha DO-TO\n" }, QStringLiteral("$1/$2 expand to captures"));

    check(writeBytes(path, QByteArray { "alpha TODO\n" }), QStringLiteral("the backslash fixture is written"));
    check(SuSearchResultApplier::apply({ captured }, QStringLiteral("\\2-\\1"), false).editsApplied == 1,
          QStringLiteral("the backslash capture form replaces once"));
    check(readBytes(path) == QByteArray { "alpha DO-TO\n" }, QStringLiteral("\\1/\\2 expand to captures"));

    // A literal search has no captures, so a dollar is ordinary text.
    check(writeBytes(path, QByteArray { "alpha TODO\n" }), QStringLiteral("the literal fixture is written"));
    SuSearchMatch literalMatch = match(path, 0, 6, 4, QStringLiteral("alpha TODO"));
    check(SuSearchResultApplier::apply({ literalMatch }, QStringLiteral("$1"), false).editsApplied == 1,
          QStringLiteral("a literal match replaces once"));
    check(readBytes(path) == QByteArray { "alpha $1\n" },
          QStringLiteral("capture syntax stays literal when there are no captures"));

    // A missing path is reported, not fatal, in best effort.
    const SuSearchApplyResult missing = SuSearchResultApplier::apply(
        { match(QDir { directory.path() }.filePath(QStringLiteral("missing.txt")), 0, 0, 3, QStringLiteral("TODO")) },
        QStringLiteral("X"), false);
    check(missing.editsApplied == 0 && missing.filesSkipped == 1,
          QStringLiteral("a missing file is skipped and counted"));

    // ... and aborts an atomic pass.
    const SuSearchApplyResult missingAtomic = SuSearchResultApplier::apply(
        { match(QDir { directory.path() }.filePath(QStringLiteral("missing.txt")), 0, 0, 3, QStringLiteral("TODO")) },
        QStringLiteral("X"), true);
    check(missingAtomic.aborted, QStringLiteral("a missing file aborts a rename"));

    return failures == 0 ? 0 : 1;
}
