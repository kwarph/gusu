// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// The C++ editor plugin: file-type claims, view type and tabs, with no language service loaded.

#include "SuEditor.h"
#include "SuEditorActionIds.h"
#include "SuEditorTheme.h"
#include "SuEditorService.h"
#include "SuEditorViewTypes.h"
#include "SuFileTypeRegistry.h"
#include "SuProjectIncludeSync.h"
#include "SuServices.h"
#include "SuPlainTextViewer.h"
#include "SuSyntaxHighlightProvider.h"
#include "SuSyntaxSelection.h"
#include "SuDocumentSyntax.h"
#include "SuFoldingController.h"
#include "SuTextEditor.h"
#include "TestPluginPaths.h"

#include <QApplication>
#include <QCheckBox>
#include <QContextMenuEvent>
#include <QMenu>
#include <QMouseEvent>
#include <QColor>
#include <QDir>
#include <QElapsedTimer>
#include <QEvent>
#include <QFile>
#include <QHelpEvent>
#include <QKeyEvent>
#include "SuCppOutlineFilters.h"
#include "SuCppTemplates.h"
#include "SuOutlineFilterItem.h"

#include <QLineEdit>
#include <QPlainTextEdit>
#include <QSettings>
#include <QTextBlock>
#include <QTextDocument>
#include <QTextLayout>
#include <QTextStream>
#include <QToolTip>
#include <QTemporaryDir>
#include <QTimer>
#include <QThread>

#include <QcwCommand.h>
#include <QcwCommandRegistry.h>
#include <QcwPreferencesManager.h>
#include <QcwPreferencesPage.h>
#include <QcwPluginLoader.h>
#include <QcwShortcutRegistry.h>
#include <QcwTabFolder.h>
#include <QcwTranslations.h>
#include <QcwWindow.h>

#include <memory>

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

/// Rich-text tooltips are HTML; compare their visible text, not their markup.
QString tooltipText(const QString& html)
{
    QTextDocument document;
    document.setHtml(html);
    return document.toPlainText();
}

QColor colorAtText(QTextDocument* document, const QString& text)
{
    if (!document)
    {
        return {};
    }

    document->adjustSize();
    for (QTextBlock block = document->firstBlock(); block.isValid(); block = block.next())
    {
        const int position = block.text().indexOf(text);
        if (position < 0 || !block.layout())
        {
            continue;
        }
        for (const QTextLayout::FormatRange& range : block.layout()->formats())
        {
            if (position >= range.start && position < range.start + range.length &&
                range.format.foreground().style() != Qt::NoBrush)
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
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
    {
        return false;
    }
    return file.write(bytes) == bytes.size();
}

QStringList contextMenuTexts(SuTextViewer* viewer, QHash<QString, QKeySequence>* shortcuts = nullptr)
{
    QStringList texts;
    if (!viewer || !viewer->viewportWidget())
    {
        return texts;
    }

    QTimer::singleShot(50, [&texts, shortcuts]()
    {
        auto* menu = qobject_cast<QMenu*>(QApplication::activePopupWidget());
        if (!menu)
        {
            texts.append(QStringLiteral("<no menu>"));
            return;
        }
        for (QAction* action : menu->actions())
        {
            if (!action->isSeparator())
            {
                texts.append(action->text());
                if (shortcuts && !action->shortcut().isEmpty())
                {
                    shortcuts->insert(action->text(), action->shortcut());
                }
            }
        }
        menu->close();
    });

    const QPoint global = viewer->viewportWidget()->mapToGlobal(QPoint(2, 2));
    QContextMenuEvent event { QContextMenuEvent::Mouse, QPoint(2, 2), global };
    QApplication::sendEvent(viewer->viewportWidget(), &event);
    return texts;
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
    QCoreApplication::setApplicationName(QStringLiteral("gusu-cpp-editor-plugin-test"));
    QCoreApplication::setOrganizationName(QStringLiteral("gusu"));
    QcwTranslations::setCatalogDirectories({ QStringLiteral(GUSU_TRANSLATIONS_DIR) });
    QcwTranslations::registerCatalogBase(QStringLiteral("gusu"));
    {
        QSettings settings;
        settings.remove(QStringLiteral("gusu/cpp/outline"));
        settings.sync();
    }

    check(loadGusuTestPlugin(QStringLiteral("gsgenericeditor")), QStringLiteral("the generic editor plugin loads"));
    check(loadGusuTestPlugin(QStringLiteral("gscppeditor")), QStringLiteral("the C++ editor plugin loads"));
    check(loadGusuTestPlugin(QStringLiteral("gscppsupport")), QStringLiteral("the C++ support plugin loads"));
    check(loadGusuTestPlugin(QStringLiteral("gseditorservice")), QStringLiteral("the editor service plugin loads"));
    check(loadGusuTestPlugin(QStringLiteral("gscppclangd")), QStringLiteral("the clangd service plugin loads"));
    check(preferencesManager->getPage(QStringLiteral("lsp/cpp/clangd")) != nullptr,
          QStringLiteral("the clangd plugin registers the LSP page"));
    check(preferencesManager->getPage(QStringLiteral("editor")) != nullptr,
          QStringLiteral("the editor service plugin registers the generic Editor page"));
    check(preferencesManager->getPage(QStringLiteral("appearance/editor")) != nullptr,
          QStringLiteral("the editor service plugin registers the Appearance page"));
    check(preferencesManager->getPage(QStringLiteral("cpp/file-header")) != nullptr,
          QStringLiteral("the C/C++ support plugin registers the File Header page"));
    check(preferencesManager->getPage(QStringLiteral("cpp/editor")) == nullptr,
          QStringLiteral("the old C/C++ editor page is gone"));
    check(preferencesManager->getPage(QStringLiteral("editor/cpp")) != nullptr,
          QStringLiteral("the C/C++ editor plugin registers Editor > C/C++"));
    check(preferencesManager->getPage(QStringLiteral("cpp/file-naming")) != nullptr,
          QStringLiteral("the C/C++ support plugin registers File Naming"));
    check(preferencesManager->getPage(QStringLiteral("cpp/file-templates")) != nullptr,
          QStringLiteral("the C/C++ support plugin registers the file templates page"));
    check(preferencesManager->getPage(QStringLiteral("cpp/outline")) != nullptr,
          QStringLiteral("the C/C++ support plugin registers the Outline page"));

    // The templates page edits exactly what File > New reads: a change here must be visible
    // through SuCppTemplates at once, and Restore Default must remove the override again. The
    // namespace is no longer a template setting; the New C++ Class dialog asks for it.
    if (auto* outlinePage = preferencesManager->getPage(QStringLiteral("cpp/outline")))
    {
        auto* functions = outlinePage->findChild<QCheckBox*>(QStringLiteral("outlineFilter_functions"));
        check(functions != nullptr && functions->isChecked(),
              QStringLiteral("the Outline page starts with functions enabled"));
        if (functions)
        {
            const QString english = functions->text();
            QcwTranslations::setLanguage(QStringLiteral("zh_CN"));
            QEvent languageChange { QEvent::LanguageChange };
            QCoreApplication::sendEvent(outlinePage, &languageChange);
            check(functions->text() != english &&
                      functions->text() ==
                          QCoreApplication::translate("SuCppOutlineFilters", "Functions and methods"),
                  QStringLiteral("the Outline filter labels follow a live language switch"));
            QcwTranslations::setLanguage(QStringLiteral("en"));
            QCoreApplication::sendEvent(outlinePage, &languageChange);
            check(functions->text() == english, QStringLiteral("the Outline filter labels return to English"));
            functions->setChecked(false);
            check(!isOutlineFilterEnabled(QString(SuCppOutlineFilters::FunctionsKey)),
                  QStringLiteral("unchecking an Outline filter writes the shared key"));
            outlinePage->restoreDefaults();
            check(isOutlineFilterEnabled(QString(SuCppOutlineFilters::FunctionsKey)),
                  QStringLiteral("the Outline page Restore Defaults shows every filter"));
        }
    }

    if (auto* templatesPage = preferencesManager->getPage(QStringLiteral("cpp/file-templates")))
    {
        auto* classHeader = templatesPage->findChild<QPlainTextEdit*>(QStringLiteral("cppTemplateClassHeader"));
        check(classHeader != nullptr, QStringLiteral("the templates page has the class header editor"));
        check(templatesPage->findChild<QLineEdit*>(QStringLiteral("cppTemplateNamespace")) == nullptr,
              QStringLiteral("the namespace field is gone from the templates page"));
        if (classHeader)
        {
            check(classHeader->toPlainText() == SuCppTemplates::defaultClassHeader(),
                  QStringLiteral("the class header starts with the built-in template"));
            classHeader->setPlainText(QStringLiteral("// custom header for ${name}\n"));
            check(SuCppTemplates::text(QString(SuCppTemplates::ClassHeaderKey)) ==
                      QStringLiteral("// custom header for ${name}\n"),
                  QStringLiteral("editing the template writes the override"));
            templatesPage->restoreDefaults();
            check(SuCppTemplates::text(QString(SuCppTemplates::ClassHeaderKey)) == SuCppTemplates::defaultClassHeader(),
                  QStringLiteral("Restore Default drops the override again"));
            check(classHeader->toPlainText() == SuCppTemplates::defaultClassHeader(),
                  QStringLiteral("Restore Default puts the built-in text back into the editor"));
        }
    }
    check(loadGusuTestPlugin(QStringLiteral("gscppclangd")), QStringLiteral("the language service plugin loads"));

    // The editor test does not need a real server; pointing the executable at a missing path
    // still registers the service, which is what the shutdown-order regression below needs.
    {
        QSettings settings;
        settings.setValue(QStringLiteral("gusu/lsp/clangd/executable"), QStringLiteral("/nonexistent/gusu-clangd"));
        settings.sync();
    }

    auto* registry = SuFileTypeRegistry::instance();
    check(registry->editorForPath(QStringLiteral("/tmp/a.cpp")) == QString { SuEditorViewTypes::CppEditor },
          QStringLiteral(".cpp is claimed by the C++ editor"));
    check(registry->editorForPath(QStringLiteral("/tmp/a.hpp")) == QString { SuEditorViewTypes::CppEditor },
          QStringLiteral(".hpp is claimed by the C++ editor"));
    check(registry->editorForPath(QStringLiteral("/tmp/a.h.in")) == QString { SuEditorViewTypes::CppEditor },
          QStringLiteral(".h.in is claimed by the C++ editor"));
    check(registry->fileTypeForPath(QStringLiteral("/tmp/a.H.IN")) == QStringLiteral("cpp"),
          QStringLiteral("the compound C++ suffix ignores case"));
    check(registry->editorForPath(QStringLiteral("/tmp/a.txt")) == QString { SuEditorViewTypes::GenericEditor },
          QStringLiteral("an unclaimed file still falls back to the generic editor"));

    SuServices::add<SuEditorService>(std::make_unique<SuEditorService>());
    QString error;
    check(SuServices::startEager(&error), QStringLiteral("the editor service starts"));
    auto* service = SuServices::get<SuEditorService>();
    check(service != nullptr, QStringLiteral("the editor service is reachable"));
    check(SuServices::get<SuProjectIncludeSync>() != nullptr,
          QStringLiteral("the C++ include synchronizer registers with the service host"));

    QTemporaryDir directory;
    if (!directory.isValid())
    {
        QTextStream { stderr } << "FAIL: cannot create a temporary directory\n";
        return 1;
    }

    // Extension-less headers are claimed by content: an include-path header with a single
    // #include, a repo-root file with only #pragma once, and a document quoting one #include
    // that must stay a document.
    check(QDir { directory.path() }.mkpath(QStringLiteral("include")),
          QStringLiteral("the extension-less fixture directory is created"));
    const QString stdHeaderPath = directory.path() + QStringLiteral("/include/vector");
    check(writeFile(stdHeaderPath, QByteArray { "#include <bits/stl_algobase.h>\n" }),
          QStringLiteral("the system-header fixture is written"));
    check(registry->fileTypeForPath(stdHeaderPath) == QStringLiteral("cpp"),
          QStringLiteral("an include-path header with no suffix is claimed as C++"));
    check(registry->editorForPath(stdHeaderPath) == QString { SuEditorViewTypes::CppEditor },
          QStringLiteral("an extension-less C++ header opens in the C++ editor"));

    const QString generatedHeaderPath = directory.path() + QStringLiteral("/generated");
    check(writeFile(generatedHeaderPath, QByteArray { "#pragma once\n" }),
          QStringLiteral("the generated header fixture is written"));
    check(registry->fileTypeForPath(generatedHeaderPath) == QStringLiteral("cpp"),
          QStringLiteral("#pragma once alone claims an extension-less header"));

    const QString notesPath = directory.path() + QStringLiteral("/NOTES");
    check(writeFile(notesPath, QByteArray { "Example usage:\n#include <foo.h>\n" }),
          QStringLiteral("the prose fixture is written"));
    check(registry->fileTypeForPath(notesPath).isEmpty(),
          QStringLiteral("a document quoting one #include stays untyped"));

    const QString scriptPath = directory.path() + QStringLiteral("/script");
    check(writeFile(scriptPath, QByteArray { "#!/bin/sh\n#include <foo.h>\n" }),
          QStringLiteral("the script fixture is written"));
    check(registry->fileTypeForPath(scriptPath).isEmpty(),
          QStringLiteral("a shebang keeps an extension-less script out of the C++ editor"));

    const QString sourcePath = directory.path() + QStringLiteral("/main.cpp");
    check(writeFile(sourcePath, QByteArray { "int main() { return 0; }\n" }),
          QStringLiteral("the C++ fixture is written"));

    TestWindow window;
    window.setId(QStringLiteral("cpp-editor-plugin-test"));
    window.setupUi();

    SuEditor* editor = service->openFile(&window, sourcePath);
    check(editor != nullptr, QStringLiteral("opening a C++ file creates an editor"));
    check(editor && editor->filePath() == sourcePath, QStringLiteral("the editor shows the C++ file"));
    check(editor && QString::fromLatin1(editor->metaObject()->className()) == QStringLiteral("SuCppEditor"),
          QStringLiteral("the C++ plugin produced SuCppEditor"));

    auto* textEditor = qobject_cast<SuTextEditor*>(editor);
    check(textEditor != nullptr, QStringLiteral("the C++ editor is a text editor"));
    if (textEditor)
    {
        auto* viewer = textEditor->findChild<SuPlainTextViewer*>();
        check(viewer && viewer->lineNumbersVisible(), QStringLiteral("a C++ editor shows the line-number gutter"));
    }
    if (textEditor && textEditor->document())
    {
        textEditor->document()->adjustSize();
        const QTextBlock first = textEditor->document()->firstBlock();
        const QList<QTextLayout::FormatRange> formats =
            first.layout() ? first.layout()->formats() : QList<QTextLayout::FormatRange> {};
        bool hasTypeColor = false;
        bool hasKeywordColor = false;
        for (const QTextLayout::FormatRange& range : formats)
        {
            if (range.start == 0 && range.length == 3 && range.format.foreground().style() != Qt::NoBrush)
            {
                hasTypeColor = true;
            }
            if (range.start == 13 && range.length == 6 && range.format.foreground().style() != Qt::NoBrush)
            {
                hasKeywordColor = true;
            }
        }
        check(hasTypeColor && hasKeywordColor, QStringLiteral("an opened C++ document receives syntax formats"));
    }
    check(window.sharedFolder() && window.sharedFolder()->count() == 1, QStringLiteral("exactly one tab is open"));
    check(editor && editor->outlineModel() != nullptr, QStringLiteral("the C++ editor provides an outline model"));
    check(editor && editor->commandHandlers().contains(QStringLiteral("gusu/Edit/definition")),
          QStringLiteral("the C++ editor provides the definition command handler"));
    check(editor && editor->commandHandlers().contains(QStringLiteral("gusu/Edit/completion")),
          QStringLiteral("the C++ editor provides the completion command handler"));
    check(editor && editor->commandHandlers().contains(QStringLiteral("gusu/Edit/typeHierarchy")),
          QStringLiteral("the C++ editor provides the type-hierarchy command handler"));
    check(editor && editor->commandHandlers().contains(QStringLiteral("gusu/Edit/rename")),
          QStringLiteral("the C++ editor provides the rename command handler"));
    check(editor && editor->commandHandlers().contains(QStringLiteral("gusu/Edit/formatDocument")),
          QStringLiteral("the C++ editor provides the merged format command handler"));
    check(editor && editor->commandHandlers().contains(QStringLiteral("gusu/Edit/codeActions")),
          QStringLiteral("the C++ editor provides the code-actions command handler"));

    // A small file uses tree-sitter: a user-defined type_identifier receives the type color.
    const QString typePath = directory.path() + QStringLiteral("/type.cpp");
    check(writeFile(typePath, QByteArray { "struct CustomType {\n    int value;\n};\n" }),
          QStringLiteral("the tree-sitter type fixture is written"));
    SuEditor* typeEditor = service->openFile(&window, typePath);
    auto* typeTextEditor = qobject_cast<SuTextEditor*>(typeEditor);
    const SuEditorTheme typeTheme =
        typeTextEditor ? SuEditorTheme::fromPalette(typeTextEditor->palette()) : SuEditorTheme::light();
    check(typeTextEditor && colorAtText(typeTextEditor->document(), QStringLiteral("CustomType")) ==
                                typeTheme.color(SuHighlightRole::Type),
          QStringLiteral("a small C++ file is highlighted by tree-sitter"));
    if (typeTextEditor)
    {
        SuFoldingController* folding = typeTextEditor->foldingController();
        check(folding != nullptr && folding->isAvailable(), QStringLiteral("a small C++ file is foldable"));
        if (folding)
        {
            window.show();
            window.resize(900, 700);
            QCoreApplication::processEvents();
            const SuFoldRange* classBody = folding->rangeStartingAt(0);
            check(classBody != nullptr && classBody->endBlock == 2, QStringLiteral("the class body is a fold range"));
            folding->foldAt(0);
            const QTextBlock hidden = typeTextEditor->document()->findBlockByNumber(1);
            const QTextBlock closing = typeTextEditor->document()->findBlockByNumber(2);
            check(hidden.isValid() && !hidden.isVisible(), QStringLiteral("folding hides the class body line"));
            check(closing.isValid() && closing.isVisible(), QStringLiteral("the closing brace stays visible"));

            // The inline placeholder previews the hidden body with the editor's colours.
            auto* typeViewer = typeTextEditor->findChild<SuPlainTextViewer*>();
            auto* typePlaceholder =
                typeViewer ? typeViewer->findChild<QWidget*>(QStringLiteral("suFoldPlaceholder")) : nullptr;
            check(typePlaceholder != nullptr, QStringLiteral("the folded C++ class gets the inline placeholder"));
            QString typeTip;
            if (typePlaceholder)
            {
                const QPoint local { 4, 4 };
                QHelpEvent helpEvent { QEvent::ToolTip, local, typePlaceholder->mapToGlobal(local) };
                QApplication::sendEvent(typePlaceholder, &helpEvent);
                typeTip = QToolTip::text();
                QToolTip::hideText();
            }
            check(tooltipText(typeTip).contains(QStringLiteral("    int value;")),
                  QStringLiteral("the C++ fold tooltip keeps the body indentation"));
            check(typeTip.contains(QStringLiteral("color:")),
                  QStringLiteral("the C++ fold tooltip is syntax-coloured; got: %1").arg(typeTip));

            folding->unfoldAll();
            check(hidden.isVisible(), QStringLiteral("unfolding restores the class body line"));
        }
    }

    // Above the measured cut-off the editor uses the lexical fallback; CustomType stays normal.
    QByteArray largeSource;
    while (largeSource.size() < 140 * 1024)
    {
        largeSource.append(QByteArray(80, ' '));
        largeSource.append('\n');
    }
    largeSource.append("struct CustomType {};\n");
    const QString largePath = directory.path() + QStringLiteral("/large.cpp");
    check(writeFile(largePath, largeSource), QStringLiteral("the large fallback fixture is written"));
    SuEditor* largeEditor = service->openFile(&window, largePath);
    auto* largeTextEditor = qobject_cast<SuTextEditor*>(largeEditor);
    const SuEditorTheme largeTheme =
        largeTextEditor ? SuEditorTheme::fromPalette(largeTextEditor->palette()) : SuEditorTheme::light();
    check(largeTextEditor && largeTextEditor->documentSyntax() && largeTextEditor->documentSyntax()->isSizeCapped() &&
              !largeTextEditor->documentSyntax()->isAvailable(),
          QStringLiteral("a large C++ file has a size-capped syntax session"));
    check(largeTextEditor && largeTextEditor->foldingController() &&
              largeTextEditor->foldingController()->isAvailable(),
          QStringLiteral("a large C++ file falls back to indentation folding"));
    check(largeTextEditor && colorAtText(largeTextEditor->document(), QStringLiteral("CustomType")) !=
                                 largeTheme.color(SuHighlightRole::Type),
          QStringLiteral("a large C++ file falls back to the lexical highlighter"));
    check(largeTextEditor && colorAtText(largeTextEditor->document(), QStringLiteral("struct")) !=
                                 largeTheme.color(SuHighlightRole::Keyword),
          QStringLiteral("an offscreen block stays unformatted on open"));
    auto* largeViewer = largeTextEditor ? largeTextEditor->findChild<SuTextViewer*>() : nullptr;
    if (largeViewer)
    {
        largeViewer->scrollToBottom();
        QCoreApplication::processEvents();
        check(colorAtText(largeTextEditor->document(), QStringLiteral("struct")) ==
                  largeTheme.color(SuHighlightRole::Keyword),
              QStringLiteral("scrolling into a large file applies the lexical formats on demand"));
    }

    SuEditor* reopened = service->openFile(&window, sourcePath);
    check(reopened == editor, QStringLiteral("opening the same C++ file reuses the tab"));
    check(window.sharedFolder() && window.sharedFolder()->count() == 3, QStringLiteral("reopening does not add a tab"));

    const QString headerPath = directory.path() + QStringLiteral("/main.hpp");
    check(writeFile(headerPath, QByteArray { "#pragma once\n" }), QStringLiteral("the header fixture is written"));
    SuEditor* header = service->openFile(&window, headerPath);
    check(header != nullptr, QStringLiteral("opening a header creates an editor"));
    check(window.sharedFolder() && window.sharedFolder()->count() == 4, QStringLiteral("the header gets its own tab"));

    // Ctrl+Tab in a C++ editor opens the header/source counterpart in the same window.
    window.show();
    QApplication::processEvents();
    const QString pairHeaderPath = directory.path() + QStringLiteral("/pair.h");
    const QString pairSourcePath = directory.path() + QStringLiteral("/pair.cpp");
    check(writeFile(pairHeaderPath, QByteArray { "#pragma once\nvoid pair();\n" }),
          QStringLiteral("the pair header is written"));
    check(writeFile(pairSourcePath, QByteArray { "#include \"pair.h\"\nvoid pair() {}\n" }),
          QStringLiteral("the pair source is written"));
    SuEditor* pairEditor = service->openFile(&window, pairHeaderPath);
    auto* pairTextEditor = qobject_cast<SuTextEditor*>(pairEditor);
    check(pairTextEditor != nullptr, QStringLiteral("the pair header opens in an editor"));
    if (pairTextEditor && window.sharedFolder())
    {
        const int tabsBefore = window.sharedFolder()->count();
        QKeyEvent key { QEvent::KeyPress, Qt::Key_Tab, Qt::ControlModifier };
        QApplication::sendEvent(pairTextEditor->findChild<SuTextViewer*>()->inputWidget(), &key);
        QCoreApplication::processEvents();
        check(window.sharedFolder()->count() == tabsBefore + 1 && service->editorForFile(pairSourcePath) != nullptr,
              QStringLiteral("Ctrl+Tab opens the header/source counterpart"));
        auto* counterpart = qobject_cast<SuTextEditor*>(service->editorForFile(pairSourcePath));
        auto* counterpartViewer = counterpart ? counterpart->findChild<SuTextViewer*>() : nullptr;
        check(counterpartViewer && counterpartViewer->inputWidget()->hasFocus(),
              QStringLiteral("Ctrl+Tab gives the counterpart editor's text input focus"));
    }

    if (pairTextEditor)
    {
        // The context menu must show the command's effective binding, not a hardcoded default:
        // a user scheme override on the Keys page has to reach this menu too.
        QcwCommandInfo formatInfo;
        formatInfo.id = QString(SuEditorActionIds::Format);
        formatInfo.category = QStringLiteral("Edit");
        formatInfo.label = QStringLiteral("Format");
        formatInfo.defaultShortcut = QKeySequence { QStringLiteral("Ctrl+Shift+I") };
        commandRegistry->registerCommand(formatInfo);
        const bool rebound = shortcutRegistry->setBindings(formatInfo.id, QStringLiteral("window"),
                                                            { QKeySequence { QStringLiteral("Ctrl+Shift+U") } });
        check(rebound, QStringLiteral("the test rebinds the Format command"));

        QHash<QString, QKeySequence> shortcuts;
        const QStringList menu = contextMenuTexts(pairTextEditor->findChild<SuTextViewer*>(), &shortcuts);
        check(menu.contains(QStringLiteral("Go to Definition")) && menu.contains(QStringLiteral("Rename Symbol...")) &&
                  menu.contains(QStringLiteral("Format")),
              QStringLiteral("the C++ editor context menu contains the language actions"));
        check(shortcuts.value(QStringLiteral("Format")) == QKeySequence { QStringLiteral("Ctrl+Shift+U") },
              QStringLiteral("the context menu Format shortcut follows the command binding: %1")
                  .arg(shortcuts.value(QStringLiteral("Format")).toString()));

        shortcutRegistry->resetBinding(formatInfo.id, QStringLiteral("window"));
        commandRegistry->unregisterCommand(formatInfo.id);
    }

    // --- Tree-sitter Extend Selection and double-click pair selection ----------------------
    const QString selectionPath = directory.path() + QStringLiteral("/selection.cpp");
    check(writeFile(selectionPath, QByteArray { "int helper(int value) {\n"
                                                "    int x = foo(value + 1);\n"
                                                "    const char* text = \"hello\";\n"
                                                "    int n = 1'000; // { in a comment\n"
                                                "    const char* braces = \"{}\";\n"
                                                "    return x;\n"
                                                "}\n" }),
          QStringLiteral("the selection fixture is written"));
    SuEditor* selectionEditor = service->openFile(&window, selectionPath);
    auto* selectionText = qobject_cast<SuTextEditor*>(selectionEditor);
    auto* selectionViewer = selectionText ? selectionText->findChild<SuPlainTextViewer*>() : nullptr;
    check(selectionText && selectionViewer && selectionText->documentSyntax() &&
              selectionText->documentSyntax()->isAvailable(),
          QStringLiteral("the selection fixture has a tree-sitter session"));
    if (selectionText && selectionViewer && selectionText->documentSyntax())
    {
        window.show();
        window.resize(900, 700);
        QCoreApplication::processEvents();

        const QString source = selectionText->text();
        const int expression = source.indexOf(QStringLiteral("value + 1"));
        QTextCursor cursor { selectionText->document() };
        cursor.setPosition(expression + 2);
        selectionViewer->setTextCursor(cursor);

        check(selectionText->commandHandlers().contains(QString(SuEditorActionIds::ExpandSelection)) &&
                  selectionText->commandHandlers().contains(QString(SuEditorActionIds::ShrinkSelection)),
              QStringLiteral("the editor provides the Expand/Shrink Selection command handlers"));
        selectionText->expandSelection();
        check(selectionText->selectedText() == QStringLiteral("value"),
              QStringLiteral("Expand Selection starts at the word: %1").arg(selectionText->selectedText()));

        selectionText->expandSelection();
        const QString expressionSelection = selectionText->selectedText();
        check(expressionSelection.contains(QStringLiteral("value + 1")) &&
                  !expressionSelection.contains(QStringLiteral("foo")),
              QStringLiteral("the next step selects the binary expression: %1").arg(expressionSelection));

        selectionText->expandSelection();
        const QString argumentSelection = selectionText->selectedText();
        check(argumentSelection.contains(QStringLiteral("value + 1")) &&
                  argumentSelection.startsWith(QLatin1Char { '(' }),
              QStringLiteral("the next step selects the argument list: %1").arg(argumentSelection));

        selectionText->expandSelection();
        const QString callSelection = selectionText->selectedText();
        check(callSelection.contains(QStringLiteral("foo")) && callSelection.contains(QStringLiteral("value + 1")),
              QStringLiteral("the next step selects the call: %1").arg(callSelection));

        selectionText->shrinkSelection();
        check(selectionText->selectedText() == argumentSelection,
              QStringLiteral("Shrink Selection returns to the argument list"));
        selectionText->shrinkSelection();
        check(selectionText->selectedText() == expressionSelection,
              QStringLiteral("another Shrink Selection returns to the binary expression"));

        selectionText->expandSelection();
        QTextCursor manual { selectionText->document() };
        manual.setPosition(0);
        selectionViewer->setTextCursor(manual);
        selectionText->shrinkSelection();
        check(selectionText->selectedText().isEmpty(),
              QStringLiteral("a manual selection clears the Expand/Shrink stack"));

        const int brace = source.indexOf(QLatin1Char { '{' });
        auto braceRange = suPairContentSelection(*selectionText->documentSyntax()->tree(), brace);
        check(braceRange &&
                  source.mid(braceRange->start, braceRange->end - braceRange->start).contains(QStringLiteral("int x")),
              QStringLiteral("the pair helper selects inside the function body"));

        const int quote = source.indexOf(QLatin1Char { '"' });
        auto quoteRange = suPairContentSelection(*selectionText->documentSyntax()->tree(), quote);
        check(quoteRange &&
                  source.mid(quoteRange->start, quoteRange->end - quoteRange->start) == QStringLiteral("hello"),
              QStringLiteral("the pair helper selects inside a string literal"));

        const int commentBrace = source.indexOf(QStringLiteral("// {")) + 3;
        check(!suPairContentSelection(*selectionText->documentSyntax()->tree(), commentBrace).has_value(),
              QStringLiteral("a brace in a comment is not a pair"));
        const int stringBrace = source.indexOf(QStringLiteral("\"{}\"")) + 1;
        check(!suPairContentSelection(*selectionText->documentSyntax()->tree(), stringBrace).has_value(),
              QStringLiteral("a brace inside a string is not a pair"));
        const int digitSeparator = source.indexOf(QLatin1Char { '\'' });
        check(!suPairContentSelection(*selectionText->documentSyntax()->tree(), digitSeparator).has_value(),
              QStringLiteral("a C++ digit separator is not a character literal"));

        QTextCursor braceCursor { selectionText->document() };
        braceCursor.setPosition(brace);
        selectionViewer->setTextCursor(braceCursor);
        QCoreApplication::processEvents();
        const QRect caret = selectionViewer->cursorRect();
        const QPoint local { caret.left() + 2, caret.top() + caret.height() / 2 };
        QMouseEvent doubleClick { QEvent::MouseButtonDblClick,
                                  QPointF { local },
                                  QPointF { selectionViewer->viewportWidget()->mapToGlobal(local) },
                                  Qt::LeftButton,
                                  Qt::LeftButton,
                                  Qt::NoModifier };
        QApplication::sendEvent(selectionViewer->viewportWidget(), &doubleClick);
        check(selectionText->selectedText().contains(QStringLiteral("int x")),
              QStringLiteral("double-clicking the opening brace selects the body: %1")
                  .arg(selectionText->selectedText().left(30)));

        // Open With must close the old editor (using the normal close confirmation) and reopen
        // the same path in the requested type; the selection fixture is clean, so this is quick.
        const auto waitForEditorType = [&](const QString& type)
        {
            QElapsedTimer timer;
            timer.start();
            while (timer.elapsed() < 3000)
            {
                if (auto* current = service->editorForFile(selectionPath); current && current->type() == type)
                {
                    return true;
                }
                QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
                QThread::msleep(10);
            }
            return false;
        };

        service->openFileWithEditor(&window, selectionPath, QString(SuEditorViewTypes::GenericEditor));
        check(waitForEditorType(QString(SuEditorViewTypes::GenericEditor)),
              QStringLiteral("Open With switches the file to the generic editor"));
        service->openFileWithEditor(&window, selectionPath, QString(SuEditorViewTypes::CppEditor));
        check(waitForEditorType(QString(SuEditorViewTypes::CppEditor)),
              QStringLiteral("Open With switches the file back to the C++ editor"));
    }

    // A consumer with text but no editor (the diff view) asks the same plugin for roles.
    auto* provider = syntaxHighlightProviderForPath(QStringLiteral("/tmp/snapshot.cpp"));
    check(provider != nullptr, QStringLiteral("the C++ editor contributes a syntax highlight provider"));
    check(provider && provider->supportsPath(QStringLiteral("/tmp/snapshot.cpp")) &&
              !provider->supportsPath(QStringLiteral("/tmp/snapshot.txt")),
          QStringLiteral("the provider claims C/C++ paths only"));
    if (provider)
    {
        const QString snapshot = QStringLiteral("struct CustomType {\n    int value; // note\n};\n");
        const SuTextHighlightSpans spans = provider->highlight(QStringLiteral("/tmp/snapshot.cpp"), snapshot);
        check(!spans.isEmpty(), QStringLiteral("the provider returns syntax roles for a snapshot"));
        const auto covers = [&spans](int start, int length, SuHighlightRole role)
        {
            for (const SuTextHighlightSpan& span : spans)
            {
                if (span.role == role && span.start <= start && span.start + span.length >= start + length)
                {
                    return true;
                }
            }
            return false;
        };
        check(covers(snapshot.indexOf(QStringLiteral("CustomType")), 10, SuHighlightRole::Type),
              QStringLiteral("the provider marks a user-defined type"));
        check(covers(snapshot.indexOf(QStringLiteral("int")), 3, SuHighlightRole::Type),
              QStringLiteral("the provider marks a primitive type"));
        check(covers(snapshot.indexOf(QStringLiteral("// note")), 7, SuHighlightRole::Comment),
              QStringLiteral("the provider marks a comment"));
        check(provider->highlight(QStringLiteral("/tmp/snapshot.cpp"), QString {}).isEmpty(),
              QStringLiteral("an empty snapshot has no roles"));
    }

    // Application shutdown runs services before the windows and tabs are destroyed. The C++
    // editor's support must tolerate its language service already being gone.
    SuServices::shutdown();
    return failures == 0 ? 0 : 1;
}
