// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuEditorActionIds.h"
#include "SuEditorService.h"
#include "SuEditorViewTypes.h"
#include "SuFileTypeRegistry.h"
#include "SuPlainTextViewer.h"
#include "SuServices.h"
#include "SuTextEditor.h"

#include <QApplication>
#include <QDir>
#include <QFile>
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
bool writeFile(const QString& path, const QByteArray& content)
{
    QFile file { path };
    return file.open(QIODevice::WriteOnly) && file.write(content) == content.size();
}
} // namespace

int main(int argc, char** argv)
{
    QApplication app { argc, argv };
    const QString dir = QStringLiteral(GUSU_PLUGIN_DIR);
    check(QcwPluginLoader::loadPlugin(dir + QStringLiteral("/libgsgenericeditor.so")), QStringLiteral("generic editor loads"));
    check(QcwPluginLoader::loadPlugin(dir + QStringLiteral("/libgseditorservice.so")), QStringLiteral("editor service loads"));
    check(QcwPluginLoader::loadPlugin(dir + QStringLiteral("/libgstomleditor.so")), QStringLiteral("toml plugin loads"));
    QString error;
    check(SuServices::startEager(&error), QStringLiteral("services start"));
    auto* registry = SuFileTypeRegistry::instance();
    check(registry->fileTypeForPath(QStringLiteral("/tmp/Cargo.toml")) == QStringLiteral("toml"),
          QStringLiteral("Cargo.toml is claimed"));
    check(registry->fileTypeForPath(QStringLiteral("/tmp/pyproject.toml")) == QStringLiteral("toml"),
          QStringLiteral("any .toml file is claimed"));
    check(registry->fileTypeForPath(QStringLiteral("/tmp/Cargo.lock")) == QStringLiteral("toml"),
          QStringLiteral("Cargo.lock is claimed by its exact file name"));
    check(registry->editorForPath(QStringLiteral("/tmp/Cargo.toml")) ==
              QString::fromLatin1(SuEditorViewTypes::TomlEditor),
          QStringLiteral("Cargo.toml maps to the TOML editor"));
    check(QString::fromLatin1(SuEditorViewTypes::TomlEditor) == QStringLiteral("gusu.SuCargoTomlEditor"),
          QStringLiteral("the view type id stays stable for saved sessions"));

    QTemporaryDir directory;
    QDir { directory.path() }.mkpath(QStringLiteral("local"));
    const QString manifest = directory.path() + QStringLiteral("/Cargo.toml");
    check(writeFile(manifest,
                    "[package]\nname = \"demo\"\n\n[dependencies]\nlocal = { path = \"local\" }\n"),
          QStringLiteral("Cargo.toml fixture is writable"));
    check(writeFile(directory.path() + QStringLiteral("/local/Cargo.toml"),
                    "[package]\nname = \"local\"\n"),
          QStringLiteral("path dependency fixture is writable"));

    TestWindow window;
    window.setId(QStringLiteral("cargo-editor-plugin-test"));
    window.setupUi();
    auto* service = SuServices::get<SuEditorService>();
    auto* editor = service ? service->openFile(&window, manifest) : nullptr;
    auto* textEditor = qobject_cast<SuTextEditor*>(editor);
    check(textEditor != nullptr, QStringLiteral("opening Cargo.toml creates SuTomlEditor"));
    if (!textEditor)
    {
        return 1;
    }
    check(textEditor->documentSyntax() != nullptr, QStringLiteral("the Cargo.toml editor owns a syntax session"));
    check(textEditor->commandHandlers().contains(QString(SuEditorActionIds::GoToDefinition)),
          QStringLiteral("the Cargo.toml editor contributes Go to Definition (F12)"));

    auto* viewer = textEditor->findChild<SuPlainTextViewer*>();
    check(viewer != nullptr, QStringLiteral("the Cargo.toml editor has a text viewer"));
    const int offset = textEditor->text().indexOf(QStringLiteral("local\"")) + 1;
    QTextCursor cursor = viewer->textCursor();
    cursor.setPosition(offset);
    viewer->setTextCursor(cursor);
    const QPoint point = viewer->cursorRect().center();
    QMouseEvent press { QEvent::MouseButtonPress, point, viewer->viewportWidget()->mapToGlobal(point),
                        Qt::LeftButton, Qt::LeftButton, Qt::ControlModifier };
    QApplication::sendEvent(viewer->viewportWidget(), &press);
    check(service->editorForFile(directory.path() + QStringLiteral("/local/Cargo.toml")) != nullptr,
          QStringLiteral("Ctrl+click on a path dependency opens its Cargo.toml"));
    return failures == 0 ? 0 : 1;
}
