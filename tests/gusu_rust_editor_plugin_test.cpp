// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// The Rust editor plugin: file-type claim, view creation, syntax session and syntax-tree Outline.

#include "TestPluginPaths.h"
#include "SuDocumentSyntax.h"
#include "SuEditorActionIds.h"
#include "SuEditorService.h"
#include "SuEditorTheme.h"
#include "SuEditorViewTypes.h"
#include "SuFileTypeRegistry.h"
#include "SuFoldingController.h"
#include "SuOutlineProxyModel.h"
#include "SuServices.h"
#include "SuSyntaxSelection.h"
#include "SuTextEditor.h"
#include "SuTextViewer.h"

#include <QAction>
#include <QApplication>
#include <QColor>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMenu>
#include <QKeyEvent>
#include <QTemporaryDir>
#include <QTextBlock>
#include <QTextDocument>
#include <QTextLayout>
#include <QTextStream>

#include <QcwCommandHandler.h>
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
    QDir {}.mkpath(QFileInfo { path }.absolutePath());
    QFile file { path };
    return file.open(QIODevice::WriteOnly) && file.write(content) == content.size();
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
} // namespace

int main(int argc, char** argv)
{
    QApplication app { argc, argv };
    const QString dir = QStringLiteral(GUSU_PLUGIN_DIR);
    check(loadGusuTestPlugin(dir + QStringLiteral("/gsgenericeditor")), QStringLiteral("the generic editor loads"));
    check(loadGusuTestPlugin(dir + QStringLiteral("/gseditorservice")), QStringLiteral("the editor service loads"));
    check(loadGusuTestPlugin(dir + QStringLiteral("/gsrusteditor")), QStringLiteral("the Rust editor plugin loads"));
    QString error;
    check(SuServices::startEager(&error), QStringLiteral("services start"));

    auto* registry = SuFileTypeRegistry::instance();
    check(registry->fileTypeForPath(QStringLiteral("/tmp/main.rs")) == QStringLiteral("rust"),
          QStringLiteral(".rs is claimed as the rust file type"));
    check(registry->editorForPath(QStringLiteral("/tmp/build.rs")) ==
              QString::fromLatin1(SuEditorViewTypes::RustEditor),
          QStringLiteral(".rs maps to gusu.SuRustEditor"));

    QTemporaryDir directory;
    const QString source = directory.path() + QStringLiteral("/src/main.rs");
    check(writeFile(source,
                    "// folded one\n"
                    "// folded two\n"
                    "// folded three\n"
                    "// folded four\n"
                    "mod util;\n"
                    "\n"
                    "pub struct Holder<'a> {\n"
                    "    /// The item.\n"
                    "    item: &'a u32,\n"
                    "    /// The count.\n"
                    "    count: u32,\n"
                    "}\n"
                    "\n"
                    "pub enum Mode {\n"
                    "    /// The first mode.\n"
                    "    First,\n"
                    "    Second,\n"
                    "}\n"
                    "\n"
                    "impl Holder<'_> {\n"
                    "    pub fn value(&self) -> u32 {\n"
                    "        *self.item\n"
                    "    }\n"
                    "}\n"
                    "\n"
                    "fn main() {\n"
                    "    let holder = Holder { item: &3 };\n"
                    "    println!(\"{}\", holder.value());\n"
                    "}\n"),
          QStringLiteral("the Rust fixture is writable"));

    TestWindow window;
    window.setId(QStringLiteral("rust-editor-plugin-test"));
    window.setupUi();
    auto* service = SuServices::get<SuEditorService>();
    auto* editor = service ? service->openFile(&window, source) : nullptr;
    auto* textEditor = qobject_cast<SuTextEditor*>(editor);
    check(textEditor != nullptr, QStringLiteral("opening a .rs file creates an editor"));
    if (!textEditor)
    {
        return 1;
    }
    check(QString::fromLatin1(textEditor->metaObject()->className()) == QStringLiteral("SuRustEditor"),
          QStringLiteral("the created editor is SuRustEditor"));
    check(textEditor->documentSyntax() != nullptr && textEditor->documentSyntax()->isAvailable(),
          QStringLiteral("the Rust editor owns an available syntax session"));
    check(textEditor->documentSyntax()->language().id == QStringLiteral("rust"),
          QStringLiteral("the syntax session uses the Rust language data"));
    check(textEditor->commandHandlers().contains(QString(SuEditorActionIds::GoToDefinition)),
          QStringLiteral("the Rust editor contributes Go to Definition (F12)"));
    check(textEditor->commandHandlers().contains(QString(SuEditorActionIds::Completion)),
          QStringLiteral("the Rust editor contributes completion"));
    check(textEditor->commandHandlers().contains(QString(SuEditorActionIds::TypeHierarchy)),
          QStringLiteral("the Rust editor contributes Open Type Hierarchy (F4)"));

    auto* selectionViewer = textEditor->findChild<SuTextViewer*>();
    check(selectionViewer != nullptr, QStringLiteral("the Rust editor has a text viewer"));
    if (selectionViewer && textEditor->documentSyntax())
    {
        const QString rustSource = textEditor->text();
        const int item = rustSource.indexOf(QStringLiteral("item: &3")) + 2;
        QTextCursor cursor { textEditor->document() };
        cursor.setPosition(item);
        selectionViewer->setTextCursor(cursor);
        textEditor->expandSelection();
        check(textEditor->selectedText() == QStringLiteral("item"),
              QStringLiteral("Rust Expand Selection starts at the field name"));
        textEditor->expandSelection();
        check(
            textEditor->selectedText().contains(QStringLiteral("item: &3")),
            QStringLiteral("Rust Expand Selection reaches the field initializer: %1").arg(textEditor->selectedText()));
        textEditor->expandSelection();
        check(textEditor->selectedText().startsWith(QLatin1Char { '{' }) &&
                  textEditor->selectedText().contains(QStringLiteral("item")),
              QStringLiteral("Rust Expand Selection reaches the field list: %1").arg(textEditor->selectedText()));
        textEditor->expandSelection();
        check(
            textEditor->selectedText().contains(QStringLiteral("Holder")),
            QStringLiteral("Rust Expand Selection reaches the struct expression: %1").arg(textEditor->selectedText()));

        const int brace = rustSource.indexOf(QLatin1Char { '{' });
        const auto braceRange = suPairContentSelection(*textEditor->documentSyntax()->tree(), brace);
        check(
            braceRange &&
                rustSource.mid(braceRange->start, braceRange->end - braceRange->start).contains(QStringLiteral("item")),
            QStringLiteral("the Rust pair helper selects inside the struct body"));

        const int quote = rustSource.indexOf(QLatin1Char { '"' });
        const auto quoteRange = suPairContentSelection(*textEditor->documentSyntax()->tree(), quote);
        check(quoteRange &&
                  rustSource.mid(quoteRange->start, quoteRange->end - quoteRange->start) == QStringLiteral("{}"),
              QStringLiteral("the Rust pair helper selects inside the format string"));

        const int lifetime = rustSource.indexOf(QStringLiteral("'a"));
        check(!suPairContentSelection(*textEditor->documentSyntax()->tree(), lifetime).has_value(),
              QStringLiteral("a Rust lifetime apostrophe is not a character literal"));
    }

    auto* folding = textEditor->foldingController();
    check(folding != nullptr, QStringLiteral("the Rust editor provides folding"));
    if (folding)
    {
        const SuFoldRange* paragraph = folding->rangeStartingAt(0);
        check(paragraph != nullptr && paragraph->endBlock == 3 && !paragraph->keepLastLine,
              QStringLiteral("four consecutive // lines are one foldable paragraph"));
        if (paragraph)
        {
            folding->foldAt(0);
            auto* document = textEditor->document();
            check(document->findBlockByNumber(0).isVisible() &&
                      !document->findBlockByNumber(1).isVisible() &&
                      !document->findBlockByNumber(2).isVisible() &&
                      !document->findBlockByNumber(3).isVisible() &&
                      document->findBlockByNumber(4).isVisible(),
                  QStringLiteral("folding the Rust comment paragraph keeps only its first line"));
        }
    }

    // Fold All / Unfold All are editor-local actions wired to the window Edit menu and the
    // context menu through command handlers.
    const auto handlers = textEditor->commandHandlers();
    auto* foldAll = handlers.value(QString(SuEditorActionIds::FoldAll));
    auto* unfoldAll = handlers.value(QString(SuEditorActionIds::UnfoldAll));
    auto* foldComments = handlers.value(QString(SuEditorActionIds::FoldComments));
    auto* unfoldComments = handlers.value(QString(SuEditorActionIds::UnfoldComments));
    check(foldAll != nullptr && unfoldAll != nullptr && foldComments != nullptr && unfoldComments != nullptr,
          QStringLiteral("the Rust editor handles all four fold commands"));
    if (foldAll && unfoldAll && folding)
    {
        check(foldAll->isEnabled(), QStringLiteral("Fold All is enabled for a foldable document"));
        foldAll->execute({});
        check(folding->hasCollapsed(), QStringLiteral("Fold All collapses every foldable region"));
        check(unfoldAll->isEnabled(), QStringLiteral("Unfold All is enabled once something is folded"));
        unfoldAll->execute({});
        check(!folding->hasCollapsed(), QStringLiteral("Unfold All expands every region"));

        check(foldComments->isEnabled(), QStringLiteral("Fold All Comments is enabled for this document"));
        foldComments->execute({});
        check(!textEditor->document()->findBlockByNumber(1).isVisible() &&
                  !textEditor->document()->findBlockByNumber(2).isVisible(),
              QStringLiteral("Fold All Comments hides the comment paragraph"));
        check(unfoldComments->isEnabled(), QStringLiteral("Unfold All Comments is enabled once comments are folded"));
        unfoldComments->execute({});
        check(textEditor->document()->findBlockByNumber(1).isVisible(),
              QStringLiteral("Unfold All Comments restores the comment paragraph"));
    }

    auto* contextMenu = textEditor->createContextMenu();
    auto* foldAction = textEditor->findChild<QAction*>(QStringLiteral("foldAllAction"));
    auto* unfoldAction = textEditor->findChild<QAction*>(QStringLiteral("unfoldAllAction"));
    auto* foldCommentsAction = textEditor->findChild<QAction*>(QStringLiteral("foldCommentsAction"));
    auto* unfoldCommentsAction = textEditor->findChild<QAction*>(QStringLiteral("unfoldCommentsAction"));
    check(contextMenu && foldAction && unfoldAction && foldCommentsAction && unfoldCommentsAction &&
              contextMenu->actions().contains(foldAction) && contextMenu->actions().contains(unfoldAction) &&
              contextMenu->actions().contains(foldCommentsAction) &&
              contextMenu->actions().contains(unfoldCommentsAction),
          QStringLiteral("the editor context menu offers all four fold commands"));
    delete contextMenu;

    auto* outline = textEditor->outlineModel();
    check(outline != nullptr, QStringLiteral("the Rust editor provides an Outline model"));
    if (outline)
    {
        outline->setActive(true);
        check(outline->rowCount() > 0, QStringLiteral("the syntax-tree Outline has rows"));

        // Doc comments inside a field/variant list are not symbols. A fallback that used the
        // first named child used to turn each `/// ...` line into a bogus "/" row.
        bool sawHolder = false;
        bool sawMode = false;
        bool bogusCommentRow = false;
        for (int row = 0; row < outline->rowCount(); ++row)
        {
            const QModelIndex index = outline->index(row, 0);
            const QString name = index.data(Qt::DisplayRole).toString();
            if (name != QStringLiteral("Holder") && name != QStringLiteral("Mode"))
            {
                continue;
            }
            sawHolder = sawHolder || name == QStringLiteral("Holder");
            sawMode = sawMode || name == QStringLiteral("Mode");

            int children = 0;
            for (int child = 0; child < outline->rowCount(index); ++child)
            {
                const QString childName =
                    outline->index(child, 0, index).data(Qt::DisplayRole).toString();
                ++children;
                bogusCommentRow = bogusCommentRow || childName == QStringLiteral("/");
            }
            if (name == QStringLiteral("Holder"))
            {
                check(children == 2, QStringLiteral("Holder lists its two fields, not doc comments"));
            }
            if (name == QStringLiteral("Mode"))
            {
                check(children == 2, QStringLiteral("Mode lists its two variants, not doc comments"));
            }
        }
        check(sawHolder && sawMode, QStringLiteral("struct and enum rows are present"));
        check(!bogusCommentRow, QStringLiteral("doc comments do not become Outline rows"));
    }

    if (selectionViewer)
    {
        QTextCursor replace { textEditor->document() };
        replace.select(QTextCursor::Document);
        replace.insertText(QStringLiteral("fn main() {\n    let s = \"hello world\";\n}\n"));
        QTextCursor at { textEditor->document() };
        at.setPosition(textEditor->text().indexOf(QStringLiteral("world")));
        selectionViewer->setTextCursor(at);
        QKeyEvent enter { QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier, QStringLiteral("\r") };
        QApplication::sendEvent(selectionViewer->inputWidget(), &enter);
        check(textEditor->text() ==
                  QStringLiteral("fn main() {\n    let s = \"hello \\\n             world\";\n}\n"),
              QStringLiteral("Enter inside a Rust string literal inserts a backslash continuation: %1")
                  .arg(textEditor->text().toHtmlEscaped()));
    }

    // Above the language cap the session is unavailable and the editor uses the lexical
    // fallback with viewport-driven formatting.
    const QString huge = directory.path() + QStringLiteral("/src/huge.rs");
    QByteArray hugeSource;
    while (hugeSource.size() < 140 * 1024)
    {
        hugeSource.append(QByteArray(80, ' '));
        hugeSource.append('\n');
    }
    hugeSource.append("fn large_fn() {}\n");
    check(writeFile(huge, hugeSource), QStringLiteral("the oversized fixture is writable"));
    auto* hugeEditor = service->openFile(&window, huge);
    auto* hugeText = qobject_cast<SuTextEditor*>(hugeEditor);
    const SuEditorTheme hugeTheme =
        hugeText ? SuEditorTheme::fromPalette(hugeText->palette()) : SuEditorTheme::light();
    check(hugeText != nullptr && hugeText->documentSyntax() != nullptr &&
              hugeText->documentSyntax()->isSizeCapped() && !hugeText->documentSyntax()->isAvailable(),
          QStringLiteral("a .rs file above the cap has a size-capped syntax session"));
    check(hugeText && hugeText->foldingController() && hugeText->foldingController()->isAvailable(),
          QStringLiteral("a large Rust file falls back to brace/comment folding"));
    check(hugeText && colorAtText(hugeText->document(), QStringLiteral("fn")) !=
                          hugeTheme.color(SuHighlightRole::Keyword),
          QStringLiteral("a large Rust file uses the lexical fallback before scrolling"));
    auto* hugeViewer = hugeText ? hugeText->findChild<SuTextViewer*>() : nullptr;
    if (hugeViewer)
    {
        hugeViewer->scrollToBottom();
        QCoreApplication::processEvents();
        check(colorAtText(hugeText->document(), QStringLiteral("fn")) ==
                  hugeTheme.color(SuHighlightRole::Keyword) &&
                  colorAtText(hugeText->document(), QStringLiteral("large_fn")) ==
                      hugeTheme.color(SuHighlightRole::Function),
              QStringLiteral("scrolling into a large Rust file applies the lexical formats on demand"));
    }

    return failures == 0 ? 0 : 1;
}
