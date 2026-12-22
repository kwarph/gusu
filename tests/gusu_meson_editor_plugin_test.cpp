// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuEditorActionIds.h"
#include "SuEditorService.h"
#include "SuEditorTheme.h"
#include "SuEditorViewTypes.h"
#include "SuFileTypeRegistry.h"
#include "SuServices.h"
#include "SuTextEditor.h"

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QMouseEvent>
#include <QTemporaryDir>
#include <QTextBlock>
#include <QTextDocument>
#include <QTextLayout>
#include <QTextStream>

#include "SuPlainTextViewer.h"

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
QColor colorAt(const QTextDocument* document, const QString& needle)
{
    for (QTextBlock block = document->firstBlock(); block.isValid(); block = block.next())
    {
        const int index = block.text().indexOf(needle);
        if (index < 0 || !block.layout())
        {
            continue;
        }
        for (const QTextLayout::FormatRange& range : block.layout()->formats())
        {
            if (index >= range.start && index < range.start + range.length)
            {
                return range.format.foreground().color();
            }
        }
    }
    return {};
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
    const QString dir = QStringLiteral(GUSU_PLUGIN_DIR);
    check(QcwPluginLoader::loadPlugin(dir + QStringLiteral("/libgsgenericeditor.so")),
          QStringLiteral("the generic editor plugin loads"));
    check(QcwPluginLoader::loadPlugin(dir + QStringLiteral("/libgseditorservice.so")),
          QStringLiteral("the editor service plugin loads"));
    check(QcwPluginLoader::loadPlugin(dir + QStringLiteral("/libgsmesoneditor.so")),
          QStringLiteral("the Meson plugin loads"));
    QString error;
    check(SuServices::startEager(&error), QStringLiteral("the services start"));
    check(SuFileTypeRegistry::instance()->fileTypeForPath(QStringLiteral("/tmp/meson.build")) ==
              QStringLiteral("meson"),
          QStringLiteral("meson.build is claimed by exact name"));
    check(SuFileTypeRegistry::instance()->editorForPath(QStringLiteral("/tmp/meson.build")) ==
              QString::fromLatin1(SuEditorViewTypes::MesonEditor),
          QStringLiteral("meson.build maps to SuMesonEditor"));

    QTemporaryDir directory;
    const QString path = directory.path() + QStringLiteral("/meson.build");
    QFile file { path };
    check(file.open(QIODevice::WriteOnly), QStringLiteral("the Meson fixture is writable"));
    file.write("project('demo', 'cpp')\n"
               "# a comment\n"
               "executable('demo', 'main.cpp')\n"
               "subdir('sub')\n"
               "if true\n"
               "  message('yes')\n"
               "endif\n");
    file.close();
    QFile mainFile { directory.path() + QStringLiteral("/main.cpp") };
    check(mainFile.open(QIODevice::WriteOnly), QStringLiteral("the source fixture is writable"));
    mainFile.write("int main() { return 0; }\n");
    mainFile.close();
    QDir { directory.path() }.mkpath(QStringLiteral("sub"));
    QFile subFile { directory.path() + QStringLiteral("/sub/meson.build") };
    check(subFile.open(QIODevice::WriteOnly), QStringLiteral("the subdir fixture is writable"));
    subFile.write("executable('sub', 'sub.cpp')\n");
    subFile.close();

    TestWindow window;
    window.setId(QStringLiteral("meson-editor-plugin-test"));
    window.setupUi();
    auto* service = SuServices::get<SuEditorService>();
    auto* editor = service ? service->openFile(&window, path) : nullptr;
    auto* textEditor = qobject_cast<SuTextEditor*>(editor);
    check(textEditor != nullptr, QStringLiteral("opening meson.build creates SuMesonEditor"));
    if (!textEditor)
    {
        return 1;
    }
    check(textEditor->documentSyntax() != nullptr, QStringLiteral("the Meson editor owns a syntax session"));
    check(textEditor->commandHandlers().contains(QString(SuEditorActionIds::GoToDefinition)),
          QStringLiteral("the Meson editor contributes Go to Definition (F12)"));

    if (textEditor->document())
    {
        textEditor->document()->adjustSize();
        const SuEditorTheme theme = SuEditorTheme::fromPalette(QApplication::palette());
        const QColor function = colorAt(textEditor->document(), QStringLiteral("executable"));
        const QColor keyword = colorAt(textEditor->document(), QStringLiteral("if true"));
        const QColor comment = colorAt(textEditor->document(), QStringLiteral("# a comment"));
        check(function.isValid() && function == theme.color(SuHighlightRole::Function),
              QStringLiteral("a Meson target function is colored"));
        check(keyword.isValid() && keyword == theme.color(SuHighlightRole::Keyword),
              QStringLiteral("a Meson if is colored"));
        check(comment.isValid() && comment == theme.color(SuHighlightRole::Comment),
              QStringLiteral("a Meson comment is colored"));
    }

    // --- Ctrl+click references ----------------------------------------------------------
    auto* viewer = textEditor->findChild<SuPlainTextViewer*>();
    check(viewer != nullptr, QStringLiteral("the Meson editor has a text viewer"));
    const auto controlClick = [&](int offset)
    {
        QTextCursor cursor = viewer->textCursor();
        cursor.setPosition(offset);
        viewer->setTextCursor(cursor);
        const QPoint point = viewer->cursorRect().center();
        QMouseEvent press { QEvent::MouseButtonPress, point, viewer->viewportWidget()->mapToGlobal(point),
                            Qt::LeftButton, Qt::LeftButton, Qt::ControlModifier };
        QApplication::sendEvent(viewer->viewportWidget(), &press);
    };

    // Hovering at the very end of the document must not index QString out of range.
    {
        QTextCursor cursor = viewer->textCursor();
        cursor.setPosition(textEditor->text().size());
        viewer->setTextCursor(cursor);
        const QPoint point = viewer->cursorRect().center();
        QMouseEvent move { QEvent::MouseMove, point, viewer->viewportWidget()->mapToGlobal(point),
                           Qt::NoButton, Qt::NoButton, Qt::ControlModifier };
        QApplication::sendEvent(viewer->viewportWidget(), &move);
    }

    const int subdirOffset = textEditor->text().indexOf(QStringLiteral("'sub'")) + 1;
    check(subdirOffset >= 0, QStringLiteral("the subdir reference is found"));
    controlClick(subdirOffset);
    check(service->editorForFile(directory.path() + QStringLiteral("/sub/meson.build")) != nullptr,
          QStringLiteral("Ctrl+click on subdir('sub') opens sub/meson.build"));
    const int sourceOffset = textEditor->text().indexOf(QStringLiteral("main.cpp"));
    check(sourceOffset >= 0, QStringLiteral("the source reference is found"));
    controlClick(sourceOffset);
    check(service->editorForFile(directory.path() + QStringLiteral("/main.cpp")) != nullptr,
          QStringLiteral("Ctrl+click on a source argument opens the file"));
    return failures == 0 ? 0 : 1;
}
