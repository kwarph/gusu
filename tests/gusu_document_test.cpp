// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// SuDocument: loading, encoding and newline policy, save/saveAs/reload, external changes.

#include "SuDocument.h"
#include "SuEditorSettings.h"

#include <QApplication>
#include <QElapsedTimer>
#include <QFile>
#include <QTemporaryDir>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextStream>
#include <QThread>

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

QByteArray readBytes(const QString& path)
{
    QFile file { path };
    if (!file.open(QIODevice::ReadOnly))
    {
        return {};
    }
    return file.readAll();
}

bool writeBytes(const QString& path, const QByteArray& bytes)
{
    QFile file { path };
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
    {
        return false;
    }
    return file.write(bytes) == bytes.size();
}

QString textOf(const SuDocument& document)
{
    return document.document()->toPlainText();
}

bool waitFor(const std::function<bool()>& condition, int timeoutMs = 3000)
{
    QElapsedTimer timer;
    timer.start();
    while (!condition() && timer.elapsed() < timeoutMs)
    {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    }
    return condition();
}

// QFileSystemWatcher only starts watching once the event loop has serviced its platform
// setup. On Windows the first change is otherwise sometimes written before the directory
// notification is armed.
void letWatcherArm(int durationMs = 100)
{
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < durationMs)
    {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        QThread::msleep(5);
    }
}
} // namespace

int main(int argc, char** argv)
{
    QApplication app { argc, argv };
    QCoreApplication::setApplicationName(QStringLiteral("gusu-document-test"));
    QCoreApplication::setOrganizationName(QStringLiteral("gusu"));

    QTemporaryDir directory;
    if (!directory.isValid())
    {
        QTextStream { stderr } << "FAIL: cannot create a temporary directory\n";
        return 1;
    }

    // --- UTF-8 with a BOM and CRLF line endings ------------------------------------------
    const QString crlfPath = directory.path() + QStringLiteral("/crlf.txt");
    const QByteArray crlfBytes { QByteArray::fromHex("efbbbf") + "alpha\r\nbeta\r\n" };
    check(writeBytes(crlfPath, crlfBytes), QStringLiteral("the CRLF fixture is written"));

    SuDocument crlfDocument;
    check(crlfDocument.load(crlfPath), QStringLiteral("the CRLF file loads"));
    check(textOf(crlfDocument) == QStringLiteral("alpha\nbeta\n"), QStringLiteral("loading normalizes CRLF to LF"));
    check(crlfDocument.newline() == SuDocument::Newline::CrLf, QStringLiteral("CRLF is detected"));
    check(crlfDocument.hasByteOrderMark(), QStringLiteral("the BOM is detected"));
    check(!crlfDocument.isModified(), QStringLiteral("a freshly loaded document is clean"));
    check(!crlfDocument.isReadOnly(), QStringLiteral("a UTF-8 file opens editable"));

    check(crlfDocument.save(), QStringLiteral("saving the document succeeds"));
    check(readBytes(crlfPath) == crlfBytes, QStringLiteral("saving keeps the BOM and CRLF line endings"));

    // --- Save As -------------------------------------------------------------------------
    const QString copyPath = directory.path() + QStringLiteral("/copy.txt");
    QString error;
    check(crlfDocument.saveAs(copyPath, &error), QStringLiteral("Save As writes the new file"));
    check(crlfDocument.path() == copyPath, QStringLiteral("Save As updates the document path"));
    check(readBytes(copyPath) == crlfBytes, QStringLiteral("Save As keeps the file representation"));

    // --- Reload --------------------------------------------------------------------------
    {
        QTextCursor cursor { crlfDocument.document() };
        cursor.movePosition(QTextCursor::End);
        cursor.insertText(QStringLiteral("changed"));
    }
    check(crlfDocument.isModified(), QStringLiteral("editing marks the document modified"));
    check(crlfDocument.reload(), QStringLiteral("reload reads the file again"));
    check(textOf(crlfDocument) == QStringLiteral("alpha\nbeta\n"), QStringLiteral("reload discards the edit"));
    check(!crlfDocument.isModified(), QStringLiteral("reload leaves the document clean"));

    // A failed reload must not turn an unsaved buffer into an empty document.
    const QString failedReloadPath = directory.path() + QStringLiteral("/failed-reload.txt");
    check(writeBytes(failedReloadPath, QByteArray { "keep\n" }),
          QStringLiteral("the reload fixture is written"));
    SuDocument failedReloadDocument;
    check(failedReloadDocument.load(failedReloadPath), QStringLiteral("the reload fixture loads"));
    {
        QTextCursor cursor { failedReloadDocument.document() };
        cursor.movePosition(QTextCursor::End);
        cursor.insertText(QStringLiteral("unsaved\n"));
    }
    check(QFile::remove(failedReloadPath), QStringLiteral("the reload fixture is removed"));
    QString failedReloadError;
    check(!failedReloadDocument.reload(&failedReloadError),
          QStringLiteral("reloading a missing file reports failure"));
    check(!failedReloadError.isEmpty(), QStringLiteral("a failed reload reports an error"));
    check(textOf(failedReloadDocument) == QStringLiteral("keep\nunsaved\n") &&
              failedReloadDocument.isModified(),
          QStringLiteral("a failed reload leaves the unsaved buffer and modified state intact"));
    check(failedReloadDocument.path() == failedReloadPath,
          QStringLiteral("a failed reload keeps the document path"));

    // --- applyTextEdits: expected text, BOM/CRLF, skipped stale ranges ---------------------
    const QString editsPath = directory.path() + QStringLiteral("/edits.txt");
    const QByteArray editsBytes { QByteArray::fromHex("efbbbf") + "alpha\r\nbeta\r\n" };
    check(writeBytes(editsPath, editsBytes), QStringLiteral("the edit fixture is written"));
    SuDocument editsDocument;
    check(editsDocument.load(editsPath), QStringLiteral("the edit fixture loads"));

    SuTextEdit first;
    first.range = { { 0, 0 }, { 0, 5 } };
    first.expected = QStringLiteral("alpha");
    first.replacement = QStringLiteral("ALPHA");
    SuTextEdit second;
    second.range = { { 1, 0 }, { 1, 4 } };
    second.expected = QStringLiteral("beta");
    second.replacement = QStringLiteral("BETA");
    check(editsDocument.applyTextEdits({ first, second }) == 2,
          QStringLiteral("both edits with matching expected text are applied"));
    check(textOf(editsDocument) == QStringLiteral("ALPHA\nBETA\n"),
          QStringLiteral("applyTextEdits changes the buffer in place"));
    check(editsDocument.isModified(), QStringLiteral("applyTextEdits marks the document modified"));
    check(editsDocument.save(), QStringLiteral("the edited document saves"));
    check(readBytes(editsPath) == QByteArray::fromHex("efbbbf") + "ALPHA\r\nBETA\r\n",
          QStringLiteral("saving after edits keeps the BOM and CRLF"));

    SuTextEdit stale;
    stale.range = { { 0, 0 }, { 0, 5 } };
    stale.expected = QStringLiteral("alpha");
    stale.replacement = QStringLiteral("NOPE");
    check(editsDocument.applyTextEdits({ stale }) == 0,
          QStringLiteral("an edit whose expected text changed is refused"));
    check(textOf(editsDocument) == QStringLiteral("ALPHA\nBETA\n"),
          QStringLiteral("a refused edit leaves the buffer alone"));

    // Expected text is built from toPlainText(), so a range that spans a paragraph separator
    // carries '\n'. QTextCursor::selectedText() reports U+2029 for it; the check normalizes
    // that instead of rejecting every multi-line edit (which used to corrupt formatting).
    SuTextEdit multiLine;
    multiLine.range = { { 0, 0 }, { 1, 0 } };
    multiLine.expected = QStringLiteral("ALPHA\n");
    multiLine.replacement = QStringLiteral("alpha\n");
    check(editsDocument.applyTextEdits({ multiLine }) == 1,
          QStringLiteral("a multi-line expected range is matched and applied"));
    check(textOf(editsDocument) == QStringLiteral("alpha\nBETA\n"),
          QStringLiteral("the multi-line edit replaces exactly its range"));

    // One stale edit makes the whole set fail before anything is written: callers retry against
    // the same ranges only when the document still describes the revision they planned against.
    SuTextEdit valid { { { 1, 0 }, { 1, 4 } }, QStringLiteral("BETA"), QStringLiteral("beta") };
    SuTextEdit staleCompanion { { { 0, 0 }, { 0, 5 } }, QStringLiteral("ALPHA"), QStringLiteral("nope") };
    check(editsDocument.applyTextEdits({ valid, staleCompanion }) == 0,
          QStringLiteral("a set with one stale range applies no edit"));
    check(textOf(editsDocument) == QStringLiteral("alpha\nBETA\n"),
          QStringLiteral("the refused set leaves the buffer alone"));

    // --- Invalid UTF-8 -------------------------------------------------------------------
    const QString binaryPath = directory.path() + QStringLiteral("/binary.dat");
    check(writeBytes(binaryPath, QByteArray { "\x80\x81\x82", 3 }),
          QStringLiteral("the binary fixture is written"));

    SuDocument binaryDocument;
    check(binaryDocument.load(binaryPath), QStringLiteral("a non-UTF-8 file still loads"));
    check(binaryDocument.isReadOnly(), QStringLiteral("a non-UTF-8 file opens read-only"));
    check(!binaryDocument.readOnlyReason().isEmpty(), QStringLiteral("the read-only reason is reported"));
    check(!binaryDocument.save(&error), QStringLiteral("saving a read-only document is refused"));

    // --- UTF-16 and legacy encodings -----------------------------------------------------
    const QString utf16Path = directory.path() + QStringLiteral("/utf16.txt");
    const QByteArray utf16Bytes = QByteArray::fromHex("fffe6100");
    check(writeBytes(utf16Path, utf16Bytes), QStringLiteral("the UTF-16 fixture is written"));
    SuDocument utf16Document;
    check(utf16Document.load(utf16Path), QStringLiteral("the UTF-16 file loads"));
    check(utf16Document.encoding() == QStringLiteral("UTF-16LE") && utf16Document.hasByteOrderMark(),
          QStringLiteral("the UTF-16LE BOM selects the encoding"));
    check(textOf(utf16Document) == QStringLiteral("a") && !utf16Document.isReadOnly(),
          QStringLiteral("the UTF-16 text is decoded and editable"));
    check(utf16Document.save() && readBytes(utf16Path) == utf16Bytes,
          QStringLiteral("saving keeps the UTF-16 encoding and BOM"));

    const QString gbkPath = directory.path() + QStringLiteral("/gbk.txt");
    const QByteArray gbkBytes = QByteArray::fromHex("d6d0cec4");
    check(writeBytes(gbkPath, gbkBytes), QStringLiteral("the GBK fixture is written"));
    SuDocument gbkDocument;
    check(gbkDocument.load(gbkPath), QStringLiteral("the GBK file loads as an undecodable document"));
    check(gbkDocument.isReadOnly() && gbkDocument.encoding() == QStringLiteral("UTF-8"),
          QStringLiteral("invalid UTF-8 without a fallback stays read-only"));
    QString reopenError;
    check(gbkDocument.reopenWithEncoding(QStringLiteral("GBK"), &reopenError),
          QStringLiteral("reopening with GBK succeeds: %1").arg(reopenError));
    check(gbkDocument.encoding() == QStringLiteral("GBK") && !gbkDocument.isReadOnly() &&
              textOf(gbkDocument) == QString::fromUtf8("中文"),
          QStringLiteral("GBK decoding produces the original text and makes it editable"));
    check(gbkDocument.save() && readBytes(gbkPath) == gbkBytes,
          QStringLiteral("saving preserves the GBK bytes"));

    const QString convertPath = directory.path() + QStringLiteral("/convert.txt");
    check(writeBytes(convertPath, QStringLiteral("中文").toUtf8()),
          QStringLiteral("the UTF-8 conversion fixture is written"));
    SuDocument convertDocument;
    check(convertDocument.load(convertPath), QStringLiteral("the conversion fixture loads"));
    check(convertDocument.convertToEncoding(QStringLiteral("GBK")) && convertDocument.isModified() &&
              convertDocument.encoding() == QStringLiteral("GBK"),
          QStringLiteral("converting changes the encoding and marks the buffer modified"));
    check(convertDocument.save() && readBytes(convertPath) == gbkBytes,
          QStringLiteral("converting writes the GBK representation on save"));

    // New empty files use the configured default encoding, BOM and newline convention.
    const SuEditorSettings savedSettings = SuEditorSettings::load();
    SuEditorSettings newFileSettings = savedSettings;
    newFileSettings.defaultEncoding = QStringLiteral("UTF-16LE");
    newFileSettings.newFileLineEnding = QStringLiteral("CRLF");
    SuEditorSettings::save(newFileSettings);
    const QString emptyPath = directory.path() + QStringLiteral("/empty.txt");
    check(writeBytes(emptyPath, QByteArray {}), QStringLiteral("the empty new-file fixture is written"));
    SuDocument emptyDocument;
    check(emptyDocument.load(emptyPath), QStringLiteral("the empty file loads"));
    check(emptyDocument.encoding() == QStringLiteral("UTF-16LE") && emptyDocument.hasByteOrderMark() &&
              emptyDocument.newline() == SuDocument::Newline::CrLf,
          QStringLiteral("a new empty file takes the configured encoding, BOM and newline defaults"));
    {
        QTextCursor cursor { emptyDocument.document() };
        cursor.insertText(QStringLiteral("hi\n"));
    }
    check(emptyDocument.save() && readBytes(emptyPath) == QByteArray::fromHex("fffe680069000d000a00"),
          QStringLiteral("saving a new UTF-16LE file writes BOM and CRLF"));
    SuEditorSettings::save(savedSettings);

    // --- A missing file ------------------------------------------------------------------
    SuDocument missingDocument;
    const QString missingPath = directory.path() + QStringLiteral("/missing.txt");
    check(!missingDocument.load(missingPath), QStringLiteral("loading a missing file reports failure"));
    check(missingDocument.isReadOnly(), QStringLiteral("a missing file leaves a read-only document"));
    check(missingDocument.path() == missingPath, QStringLiteral("a missing file keeps its path"));

    // --- External change of a clean document ---------------------------------------------
    const QString watchedPath = directory.path() + QStringLiteral("/watched.txt");
    check(writeBytes(watchedPath, QByteArray { "first\n" }), QStringLiteral("the watched fixture is written"));

    SuDocument watchedDocument;
    check(watchedDocument.load(watchedPath), QStringLiteral("the watched file loads"));
    letWatcherArm();
    check(writeBytes(watchedPath, QByteArray { "second\n" }), QStringLiteral("the watched file changes on disk"));
    check(waitFor(
              [&watchedDocument]()
    {
        return textOf(watchedDocument) == QStringLiteral("second\n");
    }),
          QStringLiteral("a clean document reloads an external change"));

    // --- External change of a modified document ------------------------------------------
    {
        QTextCursor cursor { watchedDocument.document() };
        cursor.movePosition(QTextCursor::End);
        cursor.insertText(QStringLiteral("local\n"));
    }
    bool externalSignal = false;
    QObject::connect(&watchedDocument, &SuDocument::externalChangeDetected, &watchedDocument, [&externalSignal]()
    {
        externalSignal = true;
    });
    check(writeBytes(watchedPath, QByteArray { "third\n" }), QStringLiteral("the watched file changes again"));
    check(waitFor(
              [&externalSignal]()
    {
        return externalSignal;
    }),
          QStringLiteral("a modified document reports the external change instead of reloading"));
    check(textOf(watchedDocument) == QStringLiteral("second\nlocal\n"),
          QStringLiteral("the modified buffer is preserved"));

    // --- Read-only historical snapshot ---------------------------------------------------
    const QString snapshotPath = directory.path() + QStringLiteral("/.gusu-history-abc/main.cpp");
    SuDocument snapshotDocument;
    snapshotDocument.loadSnapshot(snapshotPath, QStringLiteral("int main() {}\n"),
                                  QStringLiteral("Historical version from commit abc"));
    check(snapshotDocument.isSnapshot(), QStringLiteral("a snapshot document reports its snapshot state"));
    check(snapshotDocument.path() == snapshotPath, QStringLiteral("the snapshot keeps its pseudo path"));
    check(textOf(snapshotDocument) == QStringLiteral("int main() {}\n"),
          QStringLiteral("the snapshot holds the supplied text"));
    check(snapshotDocument.isReadOnly(), QStringLiteral("a snapshot is read-only"));
    check(snapshotDocument.readOnlyReason().contains(QStringLiteral("Historical version")),
          QStringLiteral("the snapshot reports its read-only reason"));
    check(!snapshotDocument.isMissingOnDisk(),
          QStringLiteral("a snapshot's pseudo path is not treated as a missing file"));
    check(!snapshotDocument.isModified(), QStringLiteral("a snapshot starts unmodified"));
    const QString snapshotError = snapshotDocument.readOnlyReason();
    QString saveError;
    check(!snapshotDocument.save(&saveError) && !saveError.isEmpty(), QStringLiteral("saving a snapshot is refused"));
    check(!snapshotDocument.saveAs(directory.path() + QStringLiteral("/copy.cpp"), &saveError),
          QStringLiteral("Save As on a snapshot is refused"));
    QString reloadError;
    check(!snapshotDocument.reload(&reloadError) && !reloadError.isEmpty(),
          QStringLiteral("reloading a snapshot is refused"));
    check(snapshotDocument.readOnlyReason() == snapshotError,
          QStringLiteral("a refused reload leaves the snapshot state alone"));

    // Loading a real file clears the snapshot state.
    check(snapshotDocument.load(watchedPath), QStringLiteral("the snapshot document loads a real file"));
    check(!snapshotDocument.isSnapshot(), QStringLiteral("loading a real file clears the snapshot state"));
    check(!snapshotDocument.isReadOnly(), QStringLiteral("the real file is editable again"));

    return failures == 0 ? 0 : 1;
}
