// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// SuDiffView: side-by-side alignment, padding, line numbers, decorations, scroll sync and hunk
// navigation. The test never opens a file or a VCS repository.

#include "SuDiffModel.h"
#include "SuDiffView.h"
#include "SuEditorSettings.h"
#include "SuEditorTheme.h"
#include "SuPlainTextViewer.h"

#include <QAction>
#include <QApplication>
#include <QFontMetricsF>
#include <QHelpEvent>
#include <QToolTip>
#include <QLabel>
#include <QPlainTextEdit>
#include <QScrollBar>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextLayout>
#include <QTextStream>
#include <QcwSettings.h>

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

QStringList manyLines(int count, const QString& changedLine = {})
{
    QStringList lines;
    for (int index = 0; index < count; ++index)
    {
        if (!changedLine.isEmpty() && index == count / 2)
        {
            lines.append(changedLine);
        }
        else
        {
            lines.append(QStringLiteral("line %1").arg(index));
        }
    }
    return lines;
}
} // namespace

int main(int argc, char** argv)
{
    QApplication app { argc, argv };
    QCoreApplication::setApplicationName(QStringLiteral("gusu-diff-view-test"));
    // Presentation is remembered app-wide; clear it so the fixture starts in the v1 layout.
    QSettings diffSettings = QcwSettings::get();
    diffSettings.remove(QStringLiteral("gusu/diff/layout"));
    diffSettings.remove(QStringLiteral("gusu/diff/compact"));
    QCoreApplication::setOrganizationName(QStringLiteral("gusu"));

    SuDiffModel model;
    SuDiffView view;
    view.resize(900, 500);
    view.show();
    QCoreApplication::processEvents();

    auto* left = view.findChild<SuPlainTextViewer*>(QStringLiteral("diffLeftPane"));
    auto* right = view.findChild<SuPlainTextViewer*>(QStringLiteral("diffRightPane"));
    auto* message = view.findChild<QLabel*>(QStringLiteral("diffMessage"));
    auto* status = view.findChild<QLabel*>(QStringLiteral("diffStatusLabel"));
    auto* previous = view.findChild<QAction*>(QStringLiteral("diffPreviousHunk"));
    auto* next = view.findChild<QAction*>(QStringLiteral("diffNextHunk"));
    auto* refresh = view.findChild<QAction*>(QStringLiteral("diffRefresh"));
    auto* layoutAction = view.findChild<QAction*>(QStringLiteral("diffUnifiedLayout"));
    auto* wordWrapAction = view.findChild<QAction*>(QStringLiteral("diffWordWrap"));
    check(left && right && message && status && previous && next && refresh && layoutAction && wordWrapAction,
          QStringLiteral("the view exposes its panes, message, status and actions"));

    model.setTexts(QStringLiteral("alpha\nbeta\n"), QStringLiteral("alpha\nbeta\n"));
    view.setModel(&model);
    QCoreApplication::processEvents();
    check(model.rows().size() == 2 && model.hunks().isEmpty(),
          QStringLiteral("an identical comparison has context rows only"));
    check(!wordWrapAction->isEnabled(),
          QStringLiteral("the diff Word Wrap action is disabled in side-by-side layout"));
    check(left->document()->blockCount() == 2 && right->document()->blockCount() == 2,
          QStringLiteral("the panes have the same block count"));
    check(!previous->isEnabled() && !next->isEnabled(), QStringLiteral("hunk navigation is disabled without hunks"));
    check(status->text().contains(QStringLiteral("+0 -0 ~0")),
          QStringLiteral("the status counts no changes: %1").arg(status->text()));

    model.setTexts(QStringLiteral("a\nb\n"), QStringLiteral("a\nx\nb\n"));
    QCoreApplication::processEvents();
    check(model.rows().at(1).kind == SuDiffRowKind::Added, QStringLiteral("the model has an Added row in the middle"));
    check(left->lineNumberLabel(1).isEmpty(), QStringLiteral("the padding row has no left line number"));
    check(right->lineNumberLabel(1) == QStringLiteral("2"),
          QStringLiteral("the added row shows its original right line number"));
    check(left->lineNumberLabel(2) == QStringLiteral("2"),
          QStringLiteral("the context row keeps the original left line number"));
    const QList<SuTextDecoration> rightDecorations = right->decorations(QStringLiteral("diff"));
    check(rightDecorations.size() == 1 && rightDecorations.first().fullWidth,
          QStringLiteral("the added row gets a full-width right decoration"));
    check(left->decorations(QStringLiteral("diff")).isEmpty(),
          QStringLiteral("the padding side gets no added decoration"));
    check(previous->isEnabled() && next->isEnabled(), QStringLiteral("hunks enable navigation"));

    model.setTexts(QStringLiteral("a\nb\nc\n"), QStringLiteral("a\nB\nc\n"));
    QCoreApplication::processEvents();
    check(model.rows().at(1).kind == SuDiffRowKind::Changed, QStringLiteral("a replacement is a Changed row"));
    check(left->decorations(QStringLiteral("diff")).size() == 2 &&
              right->decorations(QStringLiteral("diff")).size() == 2,
          QStringLiteral("a changed row decorates both panes and emphasizes the differing word"));

    // Unified layout: one pane, two line-number columns, removed/added rows and word emphasis.
    layoutAction->trigger();
    QCoreApplication::processEvents();
    check(view.layout() == SuDiffView::Layout::Unified, QStringLiteral("the layout action switches to unified"));
    check(wordWrapAction->isEnabled(),
          QStringLiteral("the diff Word Wrap action is available in unified layout"));
    check(right->isHidden() && !left->isHidden(), QStringLiteral("unified hides the right pane"));
    check(left->document()->blockCount() == 4, QStringLiteral("the changed line becomes a removed and an added row"));
    check(left->lineNumberLabel(0) == QStringLiteral("1 1"),
          QStringLiteral("context rows show both line numbers: %1").arg(left->lineNumberLabel(0)));
    check(left->lineNumberLabel(1).startsWith(QStringLiteral("2")),
          QStringLiteral("removed rows show the old line number"));
    check(left->lineNumberLabel(2).trimmed() == QStringLiteral("2"),
          QStringLiteral("added rows show the new line number"));
    check(left->decorations(QStringLiteral("diff")).size() == 4,
          QStringLiteral("unified changed rows carry a row and a word decoration each"));
    next->trigger();
    QCoreApplication::processEvents();
    check(left->textCursor().hasSelection() && left->textCursor().blockNumber() == 1,
          QStringLiteral("unified hunk navigation selects the removed row"));

    const SuEditorSettings previousSettings = SuEditorSettings::load();
    SuEditorSettings wrapSettings = previousSettings;
    wrapSettings.wordWrap = true;
    SuEditorSettings::save(wrapSettings);
    SuEditorSettings::publishChanged();
    QCoreApplication::processEvents();
    check(left->wordWrap() && !right->wordWrap(),
          QStringLiteral("a unified diff follows the word-wrap setting in its visible pane"));
    check(wordWrapAction->isChecked(), QStringLiteral("the diff Word Wrap action follows the setting"));

    layoutAction->trigger();
    QCoreApplication::processEvents();
    check(view.layout() == SuDiffView::Layout::SideBySide && !right->isHidden(),
          QStringLiteral("the layout action returns to side-by-side"));
    check(!left->wordWrap() && !right->wordWrap(),
          QStringLiteral("side-by-side diff stays unwrapped to keep its row alignment"));
    check(!wordWrapAction->isEnabled(),
          QStringLiteral("returning to side-by-side disables the diff Word Wrap action"));
    SuEditorSettings::save(previousSettings);
    SuEditorSettings::publishChanged();
    QCoreApplication::processEvents();
    check(wordWrapAction->isChecked() == previousSettings.wordWrap,
          QStringLiteral("the diff Word Wrap action follows the restored setting"));

    // Hunk navigation wraps and selects the changed block in both panes.
    QStringList payload;
    for (int index = 0; index < 20; ++index)
    {
        payload.append(index == 3 || index == 15 ? QStringLiteral("changed %1").arg(index) :
                                                   QStringLiteral("line %1").arg(index));
    }
    QStringList original;
    for (int index = 0; index < 20; ++index)
    {
        original.append(QStringLiteral("line %1").arg(index));
    }
    SuDiffOptions options;
    options.contextLines = 1;
    model.setOptions(options);
    model.setTexts(original.join(QLatin1Char { '\n' }), payload.join(QLatin1Char { '\n' }));
    QCoreApplication::processEvents();
    check(model.hunks().size() == 2, QStringLiteral("the view model has two hunks"));
    check(status->text().startsWith(QStringLiteral("Hunk 0/2")) &&
              status->text().contains(QStringLiteral("click a change")),
          QStringLiteral("the status starts without a selected hunk and explains how to select one: %1")
              .arg(status->text()));

    // Putting the caret on a changed line selects that hunk without F7.
    QTextCursor byCursor = right->textCursor();
    byCursor.setPosition(0);
    byCursor.movePosition(QTextCursor::Down, QTextCursor::MoveAnchor, 3);
    right->setTextCursor(byCursor);
    QCoreApplication::processEvents();
    check(view.currentHunk() == 0 && status->text().startsWith(QStringLiteral("Hunk 1/2")),
          QStringLiteral("a caret in a change selects its hunk: %1").arg(status->text()));

    previous->trigger();
    QCoreApplication::processEvents();
    check(status->text().startsWith(QStringLiteral("Hunk 2/2")),
          QStringLiteral("Previous Hunk wraps to the last hunk: %1").arg(status->text()));
    check(left->textCursor().hasSelection() && right->textCursor().hasSelection(),
          QStringLiteral("hunk navigation selects the row in both panes"));
    check(left->textCursor().blockNumber() == 15 && right->textCursor().blockNumber() == 15,
          QStringLiteral("the last hunk selects the changed block"));

    next->trigger();
    QCoreApplication::processEvents();
    check(status->text().startsWith(QStringLiteral("Hunk 1/2")),
          QStringLiteral("Next Hunk wraps back to the first hunk: %1").arg(status->text()));
    check(left->textCursor().blockNumber() == 3, QStringLiteral("the first hunk selects its changed block"));

    bool refreshed = false;
    QObject::connect(&view, &SuDiffView::refreshRequested, &view, [&refreshed]()
    {
        refreshed = true;
    });
    refresh->trigger();
    check(refreshed, QStringLiteral("Refresh emits refreshRequested"));

    // The two panes scroll together. Equal block counts and fixed height keep the pixel ranges
    // comparable.
    QStringList leftLines = manyLines(300);
    QStringList rightLines = manyLines(300, QStringLiteral("changed in the middle"));
    model.setTexts(leftLines.join(QLatin1Char { '\n' }), rightLines.join(QLatin1Char { '\n' }));
    QCoreApplication::processEvents();
    auto* leftEdit = qobject_cast<QPlainTextEdit*>(left->inputWidget());
    auto* rightEdit = qobject_cast<QPlainTextEdit*>(right->inputWidget());
    check(leftEdit && rightEdit, QStringLiteral("the panes expose their plain text edits"));
    if (leftEdit && rightEdit)
    {
        leftEdit->verticalScrollBar()->setValue(40);
        QCoreApplication::processEvents();
        check(rightEdit->verticalScrollBar()->value() == 40,
              QStringLiteral("scrolling the left pane moves the right pane: %1")
                  .arg(rightEdit->verticalScrollBar()->value()));
        rightEdit->verticalScrollBar()->setValue(80);
        QCoreApplication::processEvents();
        check(leftEdit->verticalScrollBar()->value() == 80,
              QStringLiteral("scrolling the right pane moves the left pane"));
    }

    auto* compactAction = view.findChild<QAction*>(QStringLiteral("diffCollapseUnchanged"));
    check(compactAction != nullptr, QStringLiteral("the view exposes the collapse action"));
    if (compactAction)
    {
        const int fullBlocks = left->document()->blockCount();
        auto* leftGutter = left->findChild<QWidget*>(QStringLiteral("suLineNumberArea"));
        const int fullGutterWidth = leftGutter ? leftGutter->width() : 0;
        compactAction->trigger();
        QCoreApplication::processEvents();
        check(left->document()->blockCount() < fullBlocks,
              QStringLiteral("collapsing long context shrinks the displayed rows"));
        check(leftGutter && leftGutter->width() == fullGutterWidth,
              QStringLiteral("collapsing keeps the full-file gutter width and its padding"));
        QString marker;
        int markerBlock = -1;
        for (int block = 0; block < left->document()->blockCount(); ++block)
        {
            const QString text = left->document()->findBlockByNumber(block).text();
            if (text.contains(QStringLiteral("unchanged lines")))
            {
                marker = text;
                markerBlock = block;
                break;
            }
        }
        check(!marker.isEmpty(), QStringLiteral("a collapsed gap shows an unchanged-lines marker"));
        check(compactAction->toolTip().contains(QStringLiteral("click")),
              QStringLiteral("the collapse action explains that a collapsed row can be clicked"));
        auto* gapEdit = qobject_cast<QPlainTextEdit*>(left->inputWidget());
        if (gapEdit && markerBlock >= 0)
        {
            const QTextCursor gapCursor { left->document()->findBlockByNumber(markerBlock) };
            const QRect gapRect = gapEdit->cursorRect(gapCursor);
            QHelpEvent help { QEvent::ToolTip, gapRect.center(), gapEdit->viewport()->mapToGlobal(gapRect.center()) };
            QApplication::sendEvent(left->viewportWidget(), &help);
            check(QToolTip::text().contains(QStringLiteral("expand")),
                  QStringLiteral("hovering a collapsed row explains the click-to-expand gesture; got: %1")
                      .arg(QToolTip::text()));
            QToolTip::hideText();

            // Clicking the empty area below the collapsed rows must not expand them; only a
            // click on the marker row itself does.
            const int compressedBlocks = left->document()->blockCount();
            QWidget* leftViewport = left->viewportWidget();
            const QPointF emptyLocal { 20, leftViewport->height() - 4.0 };
            QMouseEvent emptyClick {
                QEvent::MouseButtonPress, emptyLocal,     leftViewport->mapToGlobal(emptyLocal.toPoint()),
                Qt::LeftButton,           Qt::LeftButton, Qt::NoModifier
            };
            QApplication::sendEvent(leftViewport, &emptyClick);
            QCoreApplication::processEvents();
            check(left->document()->blockCount() == compressedBlocks,
                  QStringLiteral("a click in the empty space below the rows keeps them collapsed"));

            const QPointF markerLocal = gapEdit->cursorRect(gapCursor).center();
            QMouseEvent markerClick {
                QEvent::MouseButtonPress, markerLocal,    gapEdit->viewport()->mapToGlobal(markerLocal.toPoint()),
                Qt::LeftButton,           Qt::LeftButton, Qt::NoModifier
            };
            QApplication::sendEvent(leftViewport, &markerClick);
            QCoreApplication::processEvents();
            check(left->document()->blockCount() > compressedBlocks,
                  QStringLiteral("clicking the collapsed marker expands that run"));
        }
        compactAction->trigger();
        QCoreApplication::processEvents();
        check(left->document()->blockCount() == fullBlocks,
              QStringLiteral("turning collapse off restores the full file"));
    }

    view.setSideLabels(QStringLiteral("left file"), QStringLiteral("right file"));
    auto* leftLabel = view.findChild<QLabel*>(QStringLiteral("diffLeftLabel"));
    auto* rightLabel = view.findChild<QLabel*>(QStringLiteral("diffRightLabel"));
    check(leftLabel && leftLabel->text() == QStringLiteral("left file") && rightLabel &&
              rightLabel->text() == QStringLiteral("right file"),
          QStringLiteral("the side labels appear in the header"));

    model.setTexts(QString(), QString());
    QCoreApplication::processEvents();
    check(message->text().contains(QStringLiteral("nothing to compare")),
          QStringLiteral("both empty sides show the empty message"));
    check(left->decorations(QStringLiteral("diff")).isEmpty(),
          QStringLiteral("an empty comparison has no decorations"));

    QString tooManyLines;
    for (int index = 0; index <= SuDiffModel::MaxLinesPerSide; ++index)
    {
        tooManyLines += QStringLiteral("x\n");
    }
    model.setTexts(tooManyLines, QString());
    QCoreApplication::processEvents();
    check(model.isTooLarge(), QStringLiteral("the model caps the number of lines"));
    check(message->text().contains(QStringLiteral("too large")),
          QStringLiteral("the view explains an oversized comparison"));

    // A destroyed model leaves the view in a safe empty state.
    {
        auto* temporary = new SuDiffModel;
        temporary->setTexts(QStringLiteral("a"), QStringLiteral("b"));
        view.setModel(temporary);
        QCoreApplication::processEvents();
        delete temporary;
        QCoreApplication::processEvents();
        check(view.model() == nullptr && message->text().contains(QStringLiteral("No diff loaded")),
              QStringLiteral("losing the model clears the view"));
    }

    // --- Source syntax highlighting ---------------------------------------------------------
    SuDiffModel highlightModel;
    SuDiffView highlightView;
    highlightView.resize(900, 500);
    auto* highlightLeft = highlightView.findChild<SuPlainTextViewer*>(QStringLiteral("diffLeftPane"));
    auto* highlightRight = highlightView.findChild<SuPlainTextViewer*>(QStringLiteral("diffRightPane"));
    check(highlightLeft && highlightRight, QStringLiteral("the highlight fixture has both panes"));

    const QString hlLeftText = QStringLiteral("int alpha = 1;\n// note\nkeep();\n");
    const QString hlRightText = QStringLiteral("int alpha = 2;\n// note\nkeep();\nint added = 3;\n");
    highlightModel.setTexts(hlLeftText, hlRightText);
    highlightView.setModel(&highlightModel);

    const SuTextHighlightSpans hlLeftSpans {
        SuTextHighlightSpan { 0, 3, SuHighlightRole::Type },
        SuTextHighlightSpan { static_cast<int>(hlLeftText.indexOf(QStringLiteral("// note"))), 7,
                              SuHighlightRole::Comment },
    };
    const SuTextHighlightSpans hlRightSpans {
        SuTextHighlightSpan { 0, 3, SuHighlightRole::Type },
        SuTextHighlightSpan { static_cast<int>(hlRightText.indexOf(QStringLiteral("// note"))), 7,
                              SuHighlightRole::Comment },
        SuTextHighlightSpan { static_cast<int>(hlRightText.indexOf(QStringLiteral("int added"))), 3,
                              SuHighlightRole::Type },
    };
    highlightView.setSourceHighlights(hlLeftSpans, hlRightSpans);
    QCoreApplication::processEvents();

    const SuEditorTheme theme = SuEditorTheme::fromPalette(highlightLeft->palette());
    const auto hasFormat = [](QTextDocument* document, int blockNumber, int start, int length, const QColor& color)
    {
        const QTextBlock block = document ? document->findBlockByNumber(blockNumber) : QTextBlock {};
        if (!block.isValid() || !block.layout())
        {
            return false;
        }
        for (const QTextLayout::FormatRange& range : block.layout()->formats())
        {
            if (range.start == start && range.length == length && range.format.foreground().color() == color)
            {
                return true;
            }
        }
        return false;
    };
    const auto blockFormatsEmpty = [](QTextDocument* document, int blockNumber)
    {
        const QTextBlock block = document ? document->findBlockByNumber(blockNumber) : QTextBlock {};
        return block.isValid() && block.layout() && block.layout()->formats().isEmpty();
    };
    const auto blockWithText = [](QTextDocument* document, const QString& text)
    {
        if (!document)
        {
            return -1;
        }
        for (QTextBlock block = document->begin(); block.isValid(); block = block.next())
        {
            if (block.text() == text)
            {
                return block.blockNumber();
            }
        }
        return -1;
    };

    check(hasFormat(highlightLeft->document(), 0, 0, 3, theme.color(SuHighlightRole::Type)),
          QStringLiteral("side-by-side colours the left source line"));
    check(hasFormat(highlightRight->document(), 0, 0, 3, theme.color(SuHighlightRole::Type)),
          QStringLiteral("side-by-side colours the right source line"));
    check(hasFormat(highlightLeft->document(), 1, 0, 7, theme.color(SuHighlightRole::Comment)) &&
              hasFormat(highlightRight->document(), 1, 0, 7, theme.color(SuHighlightRole::Comment)),
          QStringLiteral("a context line is coloured on both sides"));
    check(hasFormat(highlightRight->document(), 3, 0, 3, theme.color(SuHighlightRole::Type)) &&
              blockFormatsEmpty(highlightLeft->document(), 3),
          QStringLiteral("an added line is coloured on the right only; its left padding stays plain"));

    // Unified rows shift every source column by the two-character marker.
    highlightView.setLayout(SuDiffView::Layout::Unified);
    QCoreApplication::processEvents();
    check(hasFormat(highlightLeft->document(), 0, 2, 3, theme.color(SuHighlightRole::Type)),
          QStringLiteral("unified colours a removed line after its marker"));
    check(hasFormat(highlightLeft->document(), 1, 2, 3, theme.color(SuHighlightRole::Type)),
          QStringLiteral("unified colours the added counterpart after its marker"));
    check(hasFormat(highlightLeft->document(), 4, 2, 3, theme.color(SuHighlightRole::Type)),
          QStringLiteral("unified colours an added line after its marker"));
    highlightView.setLayout(SuDiffView::Layout::SideBySide);
    QCoreApplication::processEvents();

    // A collapsed run of unchanged lines keeps the mapping: the gap marker stays plain and the
    // changed line after it keeps its colours.
    QStringList compactLeft { QStringLiteral("int first = 1;") };
    QStringList compactRight { QStringLiteral("int first = 2;") };
    for (int index = 0; index < 20; ++index)
    {
        compactLeft.append(QStringLiteral("line %1").arg(index));
        compactRight.append(QStringLiteral("line %1").arg(index));
    }
    compactLeft.append(QStringLiteral("int last = 1;"));
    compactRight.append(QStringLiteral("int last = 2;"));
    const QString compactLeftText = compactLeft.join(QLatin1Char { '\n' }) + QLatin1Char { '\n' };
    const QString compactRightText = compactRight.join(QLatin1Char { '\n' }) + QLatin1Char { '\n' };
    highlightModel.setTexts(compactLeftText, compactRightText);
    const int lastLeftOffset = compactLeftText.indexOf(QStringLiteral("int last"));
    const int lastRightOffset = compactRightText.indexOf(QStringLiteral("int last"));
    highlightView.setSourceHighlights({ SuTextHighlightSpan { 0, 3, SuHighlightRole::Type },
                                        SuTextHighlightSpan { lastLeftOffset, 3, SuHighlightRole::Type } },
                                      { SuTextHighlightSpan { 0, 3, SuHighlightRole::Type },
                                        SuTextHighlightSpan { lastRightOffset, 3, SuHighlightRole::Type } });
    auto* highlightCompact = highlightView.findChild<QAction*>(QStringLiteral("diffCollapseUnchanged"));
    check(highlightCompact != nullptr, QStringLiteral("the highlight fixture can collapse unchanged lines"));
    if (highlightCompact)
    {
        highlightCompact->setChecked(true);
    }
    QCoreApplication::processEvents();
    const int lastBlock = blockWithText(highlightLeft->document(), QStringLiteral("int last = 1;"));
    check(lastBlock >= 0 && hasFormat(highlightLeft->document(), lastBlock, 0, 3, theme.color(SuHighlightRole::Type)),
          QStringLiteral("a changed line after a collapsed gap keeps its colours"));
    int gapBlock = -1;
    for (QTextBlock block = highlightLeft->document()->begin(); block.isValid(); block = block.next())
    {
        if (block.text().startsWith(QStringLiteral("... ")))
        {
            gapBlock = block.blockNumber();
            break;
        }
    }
    check(gapBlock >= 0 && blockFormatsEmpty(highlightLeft->document(), gapBlock),
          QStringLiteral("the collapsed gap marker has no syntax colours"));

    // Spans that belong to another comparison are dropped instead of landing on the wrong lines.
    highlightModel.setTexts(QStringLiteral("changed\n"), QStringLiteral("changed\n"));
    QCoreApplication::processEvents();
    check(blockFormatsEmpty(highlightLeft->document(), 0),
          QStringLiteral("spans from a previous comparison are dropped"));

    // One span crossing a line break is split per source line.
    const QString multiText = QStringLiteral("a\nb\nc\n");
    highlightModel.setTexts(multiText, multiText);
    highlightView.setSourceHighlights({ SuTextHighlightSpan { 2, 3, SuHighlightRole::Comment } }, {});
    QCoreApplication::processEvents();
    check(hasFormat(highlightLeft->document(), 1, 0, 1, theme.color(SuHighlightRole::Comment)) &&
              hasFormat(highlightLeft->document(), 2, 0, 1, theme.color(SuHighlightRole::Comment)),
          QStringLiteral("a multi-line span is split onto both display rows"));

    highlightView.setSourceHighlights({}, {});
    QCoreApplication::processEvents();
    check(blockFormatsEmpty(highlightLeft->document(), 1) && blockFormatsEmpty(highlightLeft->document(), 2),
          QStringLiteral("clearing the spans removes the colours"));

    // The layout and collapsed-unchanged choices are remembered for new diff views.
    view.setLayout(SuDiffView::Layout::Unified);
    view.setCompactMode(true);
    SuDiffView inherited;
    inherited.topRightToolBar();
    check(inherited.layout() == SuDiffView::Layout::Unified && inherited.isCompactMode(),
          QStringLiteral("a new diff view starts with the remembered layout and collapse mode"));
    view.setLayout(SuDiffView::Layout::SideBySide);
    view.setCompactMode(false);

    // Both diff panes follow the editor font and tab width, including live changes.
    SuEditorSettings surface = SuEditorSettings::load();
    QFont diffFont;
    diffFont.setFamily(QStringLiteral("Courier"));
    diffFont.setPointSize(15);
    surface.font = diffFont.toString();
    surface.tabWidth = 3;
    SuEditorSettings::save(surface);
    SuEditorSettings::publishChanged();
    QCoreApplication::processEvents();
    const QList<SuPlainTextViewer*> surfaces = view.findChildren<SuPlainTextViewer*>();
    bool panesFollow = surfaces.size() == 2;
    for (SuPlainTextViewer* pane : surfaces)
    {
        auto* paneEdit = qobject_cast<QPlainTextEdit*>(pane->inputWidget());
        panesFollow = panesFollow && paneEdit && pane->font().family() == QStringLiteral("Courier") &&
                      pane->font().pointSize() == 15 &&
                      qAbs(paneEdit->tabStopDistance() -
                           QFontMetricsF { pane->font() }.horizontalAdvance(QLatin1Char { ' ' }) * 3) < 0.5;
    }
    check(panesFollow, QStringLiteral("both diff panes follow the editor font and tab width"));
    SuEditorSettings::save(SuEditorSettings::defaults());
    SuEditorSettings::publishChanged();

    if (failures == 0)
    {
        QTextStream { stdout } << "passed\n";
    }
    return failures == 0 ? 0 : 1;
}
