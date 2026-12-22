// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// The CMake editor plugin: file-type claims, the SuCmakeEditor view, highlighting, folding,
// the Outline rows and the snapshot provider. No cmake process is involved.

#include "SuEditor.h"
#include "SuEditorActionIds.h"
#include "SuEditorService.h"
#include "SuEditorTheme.h"
#include "SuEditorViewTypes.h"
#include "SuFileTypeRegistry.h"
#include "SuFoldingController.h"
#include "SuOutlineProxyModel.h"
#include "SuPlainTextViewer.h"
#include "SuServices.h"
#include "SuSyntaxHighlightProvider.h"
#include "SuTextEditor.h"

#include <QApplication>
#include <QColor>
#include <QFile>
#include <QKeyEvent>
#include <QMenu>
#include <QSettings>
#include <QTextBlock>
#include <QTextDocument>
#include <QTextLayout>
#include <QTextStream>
#include <QTemporaryDir>

#include <QcwCommandHandler.h>
#include <QcwWindowActionIds.h>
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

QColor colorAtText(QTextDocument* document, const QString& text, const QString& needle = {})
{
    if (!document)
    {
        return {};
    }
    for (QTextBlock block = document->firstBlock(); block.isValid(); block = block.next())
    {
        int index = block.text().indexOf(text);
        if (index < 0)
        {
            continue;
        }
        if (!needle.isEmpty())
        {
            const int offset = block.text().indexOf(needle, index);
            if (offset < 0 || offset >= index + text.size())
            {
                index = -1;
            }
            else
            {
                index = offset;
            }
            if (index < 0)
            {
                continue;
            }
        }
        const QList<QTextLayout::FormatRange> formats =
            block.layout() ? block.layout()->formats() : QList<QTextLayout::FormatRange> {};
        for (const QTextLayout::FormatRange& range : formats)
        {
            if (index >= range.start && index < range.start + range.length)
            {
                return range.format.foreground().color();
            }
        }
        return {};
    }
    return {};
}

bool writeFile(const QString& path, const QByteArray& bytes)
{
    QFile file { path };
    return file.open(QIODevice::WriteOnly | QIODevice::Truncate) && file.write(bytes) == bytes.size();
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
    QCoreApplication::setApplicationName(QStringLiteral("gusu-cmake-editor-plugin-test"));
    QCoreApplication::setOrganizationName(QStringLiteral("gusu"));

    const QString pluginDirectory = QStringLiteral(GUSU_PLUGIN_DIR);
    check(QcwPluginLoader::loadPlugin(pluginDirectory + QStringLiteral("/libgsgenericeditor.so")),
          QStringLiteral("the generic editor plugin loads"));
    check(QcwPluginLoader::loadPlugin(pluginDirectory + QStringLiteral("/libgseditorservice.so")),
          QStringLiteral("the editor service plugin loads"));
    check(QcwPluginLoader::loadPlugin(pluginDirectory + QStringLiteral("/libgscmakeeditor.so")),
          QStringLiteral("the CMake plugin loads"));

    QString startError;
    check(SuServices::startEager(&startError), QStringLiteral("the services start"));
    auto* service = SuServices::get<SuEditorService>();
    check(service != nullptr, QStringLiteral("the editor service is registered"));
    if (!service)
    {
        return 1;
    }

    // --- File-type claims ---------------------------------------------------------------
    auto* registry = SuFileTypeRegistry::instance();
    check(registry->fileTypeForPath(QStringLiteral("/tmp/demo/CMakeLists.txt")) == QStringLiteral("cmake"),
          QStringLiteral("CMakeLists.txt is claimed by exact name"));
    check(registry->editorForPath(QStringLiteral("/tmp/demo/CMakeLists.txt")) ==
              QString::fromLatin1(SuEditorViewTypes::CmakeEditor),
          QStringLiteral("CMakeLists.txt maps to the CMake editor"));
    check(registry->fileTypeForPath(QStringLiteral("/tmp/demo/cmake/modules/Foo.cmake")) == QStringLiteral("cmake"),
          QStringLiteral("*.cmake is claimed by suffix"));
    check(registry->fileTypeForPath(QStringLiteral("/tmp/demo/gusuConfig.cmake.in")) == QStringLiteral("cmake"),
          QStringLiteral("*.cmake.in is claimed by suffix"));
    check(registry->editorForPath(QStringLiteral("/tmp/demo/GusuConfig.CMAKE.IN")) ==
              QString::fromLatin1(SuEditorViewTypes::CmakeEditor),
          QStringLiteral("a compound CMake suffix maps to the CMake editor, ignoring case"));
    check(registry->fileTypeForPath(QStringLiteral("/tmp/demo/notes.txt")).isEmpty(),
          QStringLiteral("an ordinary .txt file is not claimed"));
    check(registry->fileTypeForPath(QStringLiteral("/tmp/demo/CMakePresets.json")).isEmpty(),
          QStringLiteral("CMakePresets.json is not claimed"));

    QTemporaryDir directory;
    check(directory.isValid(), QStringLiteral("the fixture directory exists"));

    const QString path = directory.path() + QStringLiteral("/CMakeLists.txt");
    const QByteArray content { "cmake_minimum_required(VERSION 3.20)\n"
                               "project(demo LANGUAGES CXX)\n"
                               "# a comment\n"
                               "set(SOURCES main.cpp)\n"
                               "function(my_helper arg)\n"
                               "  message(STATUS \"${arg}\")\n"
                               "endfunction()\n"
                               "if(DEFINED FOO)\n"
                               "  message(STATUS \"foo\")\n"
                               "endif()\n"
                               "add_executable(demo ${SOURCES} main.cpp)\n"
                               "target_sources(demo PRIVATE util.cpp FILE_SET headers TYPE HEADERS FILES demo.h)\n" };
    check(writeFile(path, content), QStringLiteral("the CMakeLists fixture is written"));

    TestWindow window;
    window.setId(QStringLiteral("cmake-editor-plugin-test"));
    window.setupUi();

    SuEditor* editor = service->openFile(&window, path);
    check(editor != nullptr, QStringLiteral("opening a CMakeLists.txt creates an editor"));
    check(editor && editor->filePath() == path, QStringLiteral("the editor shows the build file"));
    check(editor && QString::fromLatin1(editor->metaObject()->className()) == QStringLiteral("SuCmakeEditor"),
          QStringLiteral("the CMake plugin produced SuCmakeEditor"));

    auto* textEditor = qobject_cast<SuTextEditor*>(editor);
    check(textEditor != nullptr, QStringLiteral("the CMake editor is a text editor"));
    if (!textEditor)
    {
        return failures == 0 ? 0 : 1;
    }

    check(textEditor->documentSyntax() != nullptr, QStringLiteral("the editor owns a syntax session"));
    auto* folding = textEditor->foldingController();
    check(folding != nullptr, QStringLiteral("folding is installed from the language's folds query"));
    check(folding && folding->ranges().size() >= 2,
          QStringLiteral("the function and the if block produce fold ranges"));

    if (auto* viewer = textEditor->findChild<SuPlainTextViewer*>())
    {
        check(viewer->lineNumbersVisible(), QStringLiteral("a CMake editor shows the line-number gutter"));
    }

    // --- Highlighting -------------------------------------------------------------------
    if (textEditor->document())
    {
        textEditor->document()->adjustSize();
        const QColor function = colorAtText(textEditor->document(), QStringLiteral("add_executable"));
        const QColor keyword = colorAtText(textEditor->document(), QStringLiteral("endif"));
        const QColor comment = colorAtText(textEditor->document(), QStringLiteral("# a comment"));
        const QColor string = colorAtText(textEditor->document(), QStringLiteral("\"foo\""));
        const QColor variable =
            colorAtText(textEditor->document(), QStringLiteral("${SOURCES}"), QStringLiteral("SOURCES"));
        const QColor keywordArgument = colorAtText(textEditor->document(), QStringLiteral("PRIVATE"));
        const QColor fileSet = colorAtText(textEditor->document(), QStringLiteral("FILE_SET"));
        const QColor plainArgument = colorAtText(textEditor->document(), QStringLiteral("demo.h"));
        const SuEditorTheme theme = SuEditorTheme::fromPalette(QApplication::palette());
        check(function.isValid() && function == theme.color(SuHighlightRole::Function),
              QStringLiteral("a command name is colored as a function"));
        check(keyword.isValid() && keyword == theme.color(SuHighlightRole::Keyword),
              QStringLiteral("a block keyword is colored as a keyword"));
        check(comment.isValid() && comment == theme.color(SuHighlightRole::Comment),
              QStringLiteral("a comment is colored as a comment"));
        check(string.isValid() && string == theme.color(SuHighlightRole::String),
              QStringLiteral("a quoted argument is colored as a string"));
        check(variable.isValid() && variable == theme.color(SuHighlightRole::Variable),
              QStringLiteral("a variable name is colored as a variable"));
        check(keywordArgument.isValid() && keywordArgument == theme.color(SuHighlightRole::Keyword),
              QStringLiteral("a scope keyword (PRIVATE) is colored as a keyword"));
        check(fileSet.isValid() && fileSet == theme.color(SuHighlightRole::Keyword),
              QStringLiteral("a FILE_SET keyword is colored as a keyword"));
        check(!plainArgument.isValid(), QStringLiteral("a plain argument is not painted as a keyword"));
    }

    // --- Outline ------------------------------------------------------------------------
    auto* outline = textEditor->outlineModel();
    check(outline != nullptr, QStringLiteral("the CMake editor provides an Outline model"));
    if (outline)
    {
        outline->setActive(true);
        check(outline->rowCount() >= 2, QStringLiteral("the Outline lists the helper and the target"));
    }

    // --- Snapshot provider --------------------------------------------------------------
    auto* provider = syntaxHighlightProviderForPath(path);
    check(provider != nullptr, QStringLiteral("a snapshot provider is available for CMakeLists.txt"));
    if (provider)
    {
        const SuTextHighlightSpans spans = provider->highlight(path, QString::fromUtf8(content));
        bool hasFunction = false;
        bool hasKeyword = false;
        for (const SuTextHighlightSpan& span : spans)
        {
            hasFunction = hasFunction || span.role == SuHighlightRole::Function;
            hasKeyword = hasKeyword || span.role == SuHighlightRole::Keyword;
        }
        check(!spans.isEmpty() && hasFunction, QStringLiteral("the snapshot provider returns roles without an editor"));
        check(hasKeyword, QStringLiteral("the snapshot provider colors keyword arguments too"));
    }

    // --- Ctrl+click and Go to Definition --------------------------------------------------
    const QString mainPath = directory.path() + QStringLiteral("/main.cpp");
    const QString utilPath = directory.path() + QStringLiteral("/util.cpp");
    check(writeFile(mainPath, QByteArray { "int main() { return 0; }\n" }),
          QStringLiteral("the referenced main source is written"));
    check(writeFile(utilPath, QByteArray { "int util() { return 1; }\n" }),
          QStringLiteral("the referenced util source is written"));

    auto* viewer = textEditor->findChild<SuPlainTextViewer*>();
    check(viewer != nullptr, QStringLiteral("the CMake editor has a plain text viewer"));

    const auto pointFor = [textEditor, viewer](int offset)
    {
        QTextCursor cursor { textEditor->document() };
        cursor.setPosition(offset);
        viewer->setTextCursor(cursor);
        textEditor->document()->adjustSize();
        return viewer->cursorRect().center();
    };

    const int mainOffset = textEditor->text().lastIndexOf(QStringLiteral("main.cpp")) + 2;
    const QPoint mainPoint = pointFor(mainOffset);
    QMouseEvent press { QEvent::MouseButtonPress, QPointF(mainPoint), QPointF(mainPoint),
                        Qt::LeftButton,           Qt::LeftButton,     Qt::ControlModifier };
    QApplication::sendEvent(viewer->viewportWidget(), &press);
    check(service->editorForFile(mainPath) != nullptr, QStringLiteral("Ctrl+click opens the referenced source file"));

    auto* definition = editor->commandHandlers().value(QString(SuEditorActionIds::GoToDefinition));
    check(definition != nullptr, QStringLiteral("the CMake editor provides Go to Definition"));
    const int utilOffset = textEditor->text().indexOf(QStringLiteral("util.cpp")) + 2;
    textEditor->revealPosition(utilOffset);
    check(definition && definition->isEnabled(), QStringLiteral("Go to Definition is enabled on a source argument"));
    if (definition)
    {
        definition->execute({});
    }
    check(service->editorForFile(utilPath) != nullptr, QStringLiteral("Go to Definition opens the referenced file"));

    const int keywordOffset = textEditor->text().indexOf(QStringLiteral("PRIVATE")) + 1;
    textEditor->revealPosition(keywordOffset);
    check(definition && !definition->isEnabled(), QStringLiteral("Go to Definition is disabled on a keyword"));

    // Hover feedback: Ctrl over a reference underlines it and shows the pointing hand.
    const QPoint utilPoint = pointFor(utilOffset);
    QMouseEvent hover { QEvent::MouseMove, QPointF(utilPoint), QPointF(utilPoint),
                        Qt::NoButton,      Qt::NoButton,       Qt::ControlModifier };
    QApplication::sendEvent(viewer->viewportWidget(), &hover);
    check(!viewer->decorations(QStringLiteral("cmake/link-hover")).isEmpty(),
          QStringLiteral("Ctrl+hover underlines a reference"));
    QMouseEvent away { QEvent::MouseMove, QPointF(utilPoint), QPointF(utilPoint),
                       Qt::NoButton,      Qt::NoButton,       Qt::NoModifier };
    QApplication::sendEvent(viewer->viewportWidget(), &away);
    check(viewer->decorations(QStringLiteral("cmake/link-hover")).isEmpty(),
          QStringLiteral("the hover decoration clears without Ctrl"));

    // An edit invalidates the cached parsed model; link resolution must use the new text.
    const QString otherPath = directory.path() + QStringLiteral("/other.cpp");
    check(writeFile(otherPath, QByteArray { "int other() { return 2; }\n" }),
          QStringLiteral("the replacement source fixture is written"));
    QTextCursor replaceCursor { textEditor->document() };
    const int utilToken = textEditor->text().indexOf(QStringLiteral("util.cpp"));
    replaceCursor.setPosition(utilToken);
    replaceCursor.setPosition(utilToken + 8, QTextCursor::KeepAnchor);
    replaceCursor.insertText(QStringLiteral("other.cpp"));
    textEditor->revealPosition(utilToken + 2);
    check(definition && definition->isEnabled(),
          QStringLiteral("Go to Definition follows a reference after the text changed"));
    if (definition)
    {
        definition->execute({});
    }
    check(service->editorForFile(otherPath) != nullptr,
          QStringLiteral("the edited reference opens the new target, not the cached old one"));

    // --- Ctrl+/ uses the CMake comment token ----------------------------------------------
    {
        QTextCursor cursor { textEditor->document() };
        cursor.setPosition(0);
        viewer->setTextCursor(cursor);
        const QString original = viewer->document()->firstBlock().text();
        const auto toggleComment = [viewer]()
        {
            QKeyEvent event { QEvent::KeyPress, Qt::Key_Slash, Qt::ControlModifier, QStringLiteral("/") };
            QApplication::sendEvent(viewer->inputWidget(), &event);
        };
        toggleComment();
        check(viewer->document()->firstBlock().text() == QStringLiteral("# ") + original,
              QStringLiteral("Ctrl+/ comments a CMake line with #"));
        toggleComment();
        check(viewer->document()->firstBlock().text() == original,
              QStringLiteral("Ctrl+/ toggles the CMake comment back"));
    }

    // --- End-of-line comments also use # --------------------------------------------------
    {
        const auto lineText = [textEditor](int number)
        {
            return textEditor->document()->findBlockByNumber(number).text();
        };
        QTextCursor cursor { textEditor->document()->findBlockByNumber(1) };
        viewer->setTextCursor(cursor);
        const QString original = lineText(1);
        const auto triggerEndOfLine = [textEditor]()
        {
            QMenu* menu = textEditor->createContextMenu();
            QAction* found = nullptr;
            for (QAction* action : menu->actions())
            {
                if (action->text() == QStringLiteral("Toggle End-of-Line Comment"))
                {
                    found = action;
                    break;
                }
            }
            if (found)
            {
                found->trigger();
            }
            delete menu;
            return found != nullptr;
        };
        check(triggerEndOfLine(), QStringLiteral("the CMake context menu offers the end-of-line comment action"));
        check(lineText(1) == original + QStringLiteral(" #"),
              QStringLiteral("the CMake end-of-line comment appends #"));
        check(triggerEndOfLine(), QStringLiteral("the end-of-line action runs again"));
        check(lineText(1) == original, QStringLiteral("the CMake end-of-line comment toggles back"));
    }

    // --- A configured template still highlights after its leading placeholder -----------------
    const QString templatePath = directory.path() + QStringLiteral("/gusuConfig.cmake.in");
    const QByteArray templateContent { "@PACKAGE_INIT@\n"
                                      "\n"
                                      "include(CMakeFindDependencyMacro)\n"
                                      "find_dependency(Qt6 6.9 COMPONENTS Widgets)\n" };
    check(writeFile(templatePath, templateContent),
          QStringLiteral("the CMake config template fixture is written"));
    SuEditor* templateEditor = service->openFile(&window, templatePath);
    check(templateEditor != nullptr, QStringLiteral("a *.cmake.in template opens in an editor"));
    auto* templateTextEditor = qobject_cast<SuTextEditor*>(templateEditor);
    check(templateTextEditor != nullptr, QStringLiteral("the CMake template uses the CMake text editor"));
    if (templateTextEditor && templateTextEditor->document())
    {
        templateTextEditor->document()->adjustSize();
        const QColor include = colorAtText(templateTextEditor->document(), QStringLiteral("include"));
        const QColor dependency =
            colorAtText(templateTextEditor->document(), QStringLiteral("find_dependency"));
        const SuEditorTheme theme = SuEditorTheme::fromPalette(QApplication::palette());
        check(include.isValid() && include == theme.color(SuHighlightRole::Function),
              QStringLiteral("a command after the @PACKAGE_INIT@ placeholder is still highlighted"));
        check(dependency.isValid() && dependency == theme.color(SuHighlightRole::Function),
              QStringLiteral("the remainder of the template still parses after the placeholder"));
    }

    // --- A broken file still opens -------------------------------------------------------
    const QString brokenPath = directory.path() + QStringLiteral("/broken.cmake");
    check(writeFile(brokenPath, QByteArray { "add_executable(app main.cpp)\n)\n" }),
          QStringLiteral("the broken fixture is written"));
    SuEditor* broken = service->openFile(&window, brokenPath);
    check(broken != nullptr, QStringLiteral("a file with a parse error still opens"));

    return failures == 0 ? 0 : 1;
}
