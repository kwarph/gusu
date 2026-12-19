// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// Following a file that moved: SuDocument::setPath, SuTextEditor::fileMoved and the editor
// service's path remapping.

#include "SuDocument.h"
#include "SuEditorService.h"
#include "SuTextEditor.h"

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QTextCursor>
#include <QTextDocument>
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

bool writeFile(const QString& path, const QByteArray& bytes)
{
    QDir {}.mkpath(QFileInfo { path }.absolutePath());
    QFile file { path };
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
    {
        return false;
    }
    return file.write(bytes) == bytes.size();
}

QString readFile(const QString& path)
{
    QFile file { path };
    if (!file.open(QIODevice::ReadOnly))
    {
        return {};
    }
    return QString::fromUtf8(file.readAll());
}

void appendText(SuTextEditor& editor, const QString& text)
{
    QTextCursor cursor { editor.document() };
    cursor.movePosition(QTextCursor::End);
    cursor.insertText(text);
}
} // namespace

int main(int argc, char** argv)
{
    QApplication app { argc, argv };
    QCoreApplication::setApplicationName(QStringLiteral("gusu-editor-lifecycle-test"));

    QTemporaryDir directory;
    if (!directory.isValid())
    {
        QTextStream { stderr } << "FAIL: cannot create a temporary directory\n";
        return 1;
    }

    const QString root = directory.path();
    const QString file = root + QStringLiteral("/file.txt");
    const QString moved = root + QStringLiteral("/moved.txt");
    check(writeFile(file, QByteArray { "alpha\n" }), QStringLiteral("the fixture is written"));

    // --- SuDocument::setPath keeps the buffer and the state --------------------------------
    SuDocument document;
    int pathChanges = 0;
    QObject::connect(&document, &SuDocument::pathChanged, &document, [&pathChanges](const QString&)
    {
        ++pathChanges;
    });

    check(document.load(file), QStringLiteral("the document loads"));
    {
        QTextCursor cursor { document.document() };
        cursor.movePosition(QTextCursor::End);
        cursor.insertText(QStringLiteral("beta\n"));
    }
    check(document.isModified(), QStringLiteral("the document is dirty before the move"));

    check(QFile::rename(file, moved), QStringLiteral("the file is renamed on disk"));
    document.setPath(moved);
    check(document.path() == moved, QStringLiteral("setPath takes the new path without reading the file"));
    check(document.isModified(), QStringLiteral("the buffer stays dirty across the move"));
    check(document.document()->toPlainText() == QStringLiteral("alpha\nbeta\n"),
          QStringLiteral("the buffer survives the move"));
    check(pathChanges == 2, QStringLiteral("the move announces the path change (load and setPath)"));
    check(!document.isMissingOnDisk(), QStringLiteral("the moved file exists at its new path"));

    QString error;
    check(document.save(&error), QStringLiteral("saving after the move succeeds: %1").arg(error));
    check(readFile(moved) == QStringLiteral("alpha\nbeta\n"), QStringLiteral("saving writes to the new path"));
    check(!QFileInfo::exists(file), QStringLiteral("the old path is not written"));

    QFile::remove(moved);
    check(document.isMissingOnDisk(), QStringLiteral("a removed file is reported as missing"));

    // --- SuTextEditor::fileMoved ----------------------------------------------------------
    const QString editorFile = root + QStringLiteral("/editor.txt");
    const QString editorMoved = root + QStringLiteral("/editor-moved.txt");
    check(writeFile(editorFile, QByteArray { "one\n" }), QStringLiteral("the editor fixture is written"));

    SuTextEditor editor;
    editor.openPath(editorFile);
    appendText(editor, QStringLiteral("two\n"));
    editor.fileMoved(editorMoved);
    check(editor.filePath() == editorMoved, QStringLiteral("fileMoved changes the editor path"));
    check(editor.text() == QStringLiteral("one\ntwo\n"), QStringLiteral("the editor keeps its buffer"));
    check(editor.windowTitle() == QStringLiteral("editor-moved.txt"),
          QStringLiteral("the tab title follows the new name"));
    check(editor.isModified(), QStringLiteral("the editor is still dirty after the move"));

    error.clear();
    check(editor.saveDocument(&error), QStringLiteral("saving the moved editor succeeds: %1").arg(error));
    check(readFile(editorMoved) == QStringLiteral("one\ntwo\n"),
          QStringLiteral("the moved editor writes the new path"));

    // --- SuEditorService::remapPaths ------------------------------------------------------
    const QString otherFile = root + QStringLiteral("/other.txt");
    check(writeFile(otherFile, QByteArray { "other\n" }), QStringLiteral("the unrelated fixture is written"));

    SuEditorService service;
    SuTextEditor nested;
    nested.openPath(editorMoved);
    SuTextEditor unrelated;
    unrelated.openPath(otherFile);
    service.trackEditor(&nested);
    service.trackEditor(&unrelated);

    check(service.editorForFile(editorMoved) == &nested, QStringLiteral("the service finds the tracked editor"));

    const QString oldRoot = root + QStringLiteral("/tree");
    const QString newRoot = root + QStringLiteral("/tree-moved");
    check(QDir {}.mkpath(oldRoot) && QDir {}.mkpath(newRoot), QStringLiteral("both directories exist"));
    const QString nestedFile = oldRoot + QStringLiteral("/nested.txt");
    check(writeFile(nestedFile, QByteArray { "nested\n" }), QStringLiteral("the nested fixture is written"));
    SuTextEditor inside;
    inside.openPath(nestedFile);
    service.trackEditor(&inside);

    service.remapPaths(oldRoot, newRoot);
    const QString expectedInside = newRoot + QStringLiteral("/nested.txt");
    check(inside.filePath() == expectedInside, QStringLiteral("a directory move remaps nested editors"));
    check(unrelated.filePath() == otherFile, QStringLiteral("editors outside the moved directory are untouched"));
    check(service.editorsUnder(newRoot).size() == 1, QStringLiteral("the remapped editor is under the new root"));
    check(service.editorsUnder(oldRoot).isEmpty(), QStringLiteral("nothing is left under the old root"));

    return failures == 0 ? 0 : 1;
}
