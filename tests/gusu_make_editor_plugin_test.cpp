// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuEditorActionIds.h"
#include "SuEditorSettings.h"
#include "SuEditorService.h"
#include "SuEditorViewTypes.h"
#include "SuFileTypeRegistry.h"
#include "SuPlainTextViewer.h"
#include "SuServices.h"
#include "SuTextEditor.h"
#include "SuTextViewer.h"

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QKeyEvent>
#include <QSettings>
#include <QMouseEvent>
#include <QTemporaryDir>
#include <QTextStream>

#include <QcwPluginLoader.h>
#include <QcwTabFolder.h>
#include <QcwWindow.h>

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

class TestWindow : public QcwWindow
{
public:
    QcwTabFolder* createSharedFolder() override
    {
        return new QcwTabFolder { this };
    }
};
} // namespace

int main(int argc, char** argv)
{
    QApplication app { argc, argv };
    QSettings().setValue(QString::fromLatin1(SuEditorSettings::InsertSpacesKey), true);
    const QString dir = QStringLiteral(GUSU_PLUGIN_DIR);
    check(QcwPluginLoader::loadPlugin(dir + QStringLiteral("/libgsgenericeditor.so")), QStringLiteral("generic editor loads"));
    check(QcwPluginLoader::loadPlugin(dir + QStringLiteral("/libgseditorservice.so")), QStringLiteral("editor service loads"));
    check(QcwPluginLoader::loadPlugin(dir + QStringLiteral("/libgsmakeeditor.so")), QStringLiteral("Make plugin loads"));
    QString error;
    check(SuServices::startEager(&error), QStringLiteral("services start"));
    auto* registry = SuFileTypeRegistry::instance();
    check(registry->fileTypeForPath(QStringLiteral("/tmp/Makefile")) == QStringLiteral("make"),
          QStringLiteral("Makefile is claimed"));
    check(registry->editorForPath(QStringLiteral("/tmp/Makefile")) ==
              QString::fromLatin1(SuEditorViewTypes::MakeEditor),
          QStringLiteral("Makefile maps to SuMakeEditor"));

    QTemporaryDir directory;
    const QString makefile = directory.path() + QStringLiteral("/Makefile");
    QFile file { makefile };
    check(file.open(QIODevice::WriteOnly), QStringLiteral("Makefile fixture is writable"));
    file.write("# comment\nCC := gcc\nSOURCES = main.c util.c\nall: app\napp: $(SOURCES)\n\t$(CC) -o app $(SOURCES)\n"
               "include config.mk\n");
    file.close();
    for (const QString& name : { QStringLiteral("main.c"), QStringLiteral("util.c"), QStringLiteral("config.mk") })
    {
        QFile fixture { directory.path() + QLatin1Char('/') + name };
        check(fixture.open(QIODevice::WriteOnly), QStringLiteral("%1 fixture is writable").arg(name));
        fixture.close();
    }

    TestWindow window;
    window.setId(QStringLiteral("make-editor-plugin-test"));
    window.setupUi();
    auto* service = SuServices::get<SuEditorService>();
    auto* editor = service ? service->openFile(&window, makefile) : nullptr;
    auto* textEditor = qobject_cast<SuTextEditor*>(editor);
    check(textEditor != nullptr, QStringLiteral("opening Makefile creates SuMakeEditor"));
    if (!textEditor)
    {
        return 1;
    }
    check(textEditor->documentSyntax() != nullptr, QStringLiteral("the Make editor owns a syntax session"));
    check(textEditor->commandHandlers().contains(QString(SuEditorActionIds::GoToDefinition)),
          QStringLiteral("the Make editor contributes Go to Definition (F12)"));

    auto* viewer = textEditor->findChild<SuPlainTextViewer*>();
    check(viewer != nullptr, QStringLiteral("the Make editor has a text viewer"));
    const int offset = textEditor->text().indexOf(QStringLiteral("main.c"));
    QTextCursor cursor = viewer->textCursor();
    cursor.setPosition(offset);
    viewer->setTextCursor(cursor);
    const QPoint point = viewer->cursorRect().center();
    QMouseEvent press { QEvent::MouseButtonPress, point, viewer->viewportWidget()->mapToGlobal(point),
                        Qt::LeftButton, Qt::LeftButton, Qt::ControlModifier };
    QApplication::sendEvent(viewer->viewportWidget(), &press);
    check(service->editorForFile(directory.path() + QStringLiteral("/main.c")) != nullptr,
          QStringLiteral("Ctrl+click on a prerequisite opens the file"));

    // Make recipes need literal tabs even when the global Editor preference inserts spaces.
    QTextCursor end = viewer->textCursor();
    end.movePosition(QTextCursor::End);
    viewer->setTextCursor(end);
    QKeyEvent tab { QEvent::KeyPress, Qt::Key_Tab, Qt::NoModifier, QStringLiteral("\t") };
    QApplication::sendEvent(viewer->inputWidget(), &tab);
    check(textEditor->text().endsWith(QLatin1Char('\t')),
          QStringLiteral("Tab inserts a literal tab in the Makefile editor"));
    return failures == 0 ? 0 : 1;
}
