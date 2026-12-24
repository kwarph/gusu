// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// SuPlainTextViewer: the default fixed font and the current-line highlight. The editor turns
// the highlight on; a plain viewer starts with none.

#include "SuEditorTheme.h"
#include "SuFoldingController.h"
#include "SuHighlighter.h"
#include "SuIconNames.h"
#include "SuIcons.h"
#include "SuPlainTextViewer.h"
#include "SuTextViewer.h"

#include <QApplication>
#include <QEvent>
#include <QFont>
#include <QFontDatabase>
#include <QAction>
#include <QHelpEvent>
#include <QMenu>
#include <QMouseEvent>
#include <QPlainTextEdit>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextFormat>
#include <QScreen>
#include <QSyntaxHighlighter>
#include <QTextStream>
#include <QToolTip>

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

class FormatOnlyHighlighter : public QSyntaxHighlighter
{
public:
    explicit FormatOnlyHighlighter(QTextDocument* document) :
        QSyntaxHighlighter { document }
    {
    }

protected:
    void highlightBlock(const QString& text) override
    {
        if (!text.isEmpty())
        {
            setFormat(0, 1, QTextCharFormat {});
        }
    }
};

class CountingHighlighter : public SuHighlighter
{
public:
    explicit CountingHighlighter(QTextDocument* document) :
        SuHighlighter { document }
    {
    }

    int blocks { 0 };

protected:
    void highlightBlock(const QString&) override
    {
        ++blocks;
    }
};

/// Rich-text tooltips are HTML; compare their visible text, not their markup.
QString tooltipText(const QString& html)
{
    QTextDocument document;
    document.setHtml(html);
    return document.toPlainText();
}
} // namespace

int main(int argc, char** argv)
{
    QApplication app { argc, argv };
    QCoreApplication::setApplicationName(QStringLiteral("gusu-text-viewer-test"));
    QCoreApplication::setOrganizationName(QStringLiteral("gusu"));

    QTextDocument document;
    document.setPlainText(QStringLiteral("alpha\nbeta\ngamma\n"));

    SuPlainTextViewer viewer;
    viewer.setDocument(&document);

    auto* edit = qobject_cast<QPlainTextEdit*>(viewer.inputWidget());
    check(edit != nullptr, QStringLiteral("the viewer wraps a plain text edit"));
    if (!edit)
    {
        return 1;
    }

    {
        QTextDocument signalDocument;
        signalDocument.setPlainText(QStringLiteral("one\ntwo\n"));
        SuPlainTextViewer signalViewer;
        signalViewer.setDocument(&signalDocument);
        int textChanges = 0;
        QObject::connect(&signalViewer, &SuTextViewer::textChanged, &signalViewer, [&textChanges]()
        {
            ++textChanges;
        });
        FormatOnlyHighlighter highlighter { &signalDocument };
        highlighter.rehighlight();
        QCoreApplication::processEvents();
        check(textChanges == 0, QStringLiteral("a format-only repaint does not report a text edit"));
        QTextCursor cursor { &signalDocument };
        cursor.insertText(QStringLiteral("x"));
        check(textChanges > 0, QStringLiteral("an actual text edit reports textChanged"));
    }

    // Folding hides blocks while the first and last visible block stay far apart by number.
    // A viewport refresh must not spend its time re-highlighting the hidden blocks between them.
    {
        QTextDocument hiddenDocument;
        hiddenDocument.setPlainText(QStringLiteral("zero\none\ntwo\nthree\nfour\n"));
        CountingHighlighter highlighter { &hiddenDocument };
        highlighter.setViewportBlockRange(0, 4);
        for (int block = 1; block <= 3; ++block)
        {
            hiddenDocument.findBlockByNumber(block).setVisible(false);
        }
        highlighter.blocks = 0;
        highlighter.refreshVisibleBlocks();
        check(highlighter.blocks == 2,
              QStringLiteral("the viewport refresh skips hidden blocks between the visible ends; got %1")
                  .arg(highlighter.blocks));
        highlighter.blocks = 0;
        highlighter.refreshVisibleBlocks();
        check(highlighter.blocks == 0,
              QStringLiteral("a repeated viewport refresh does not re-highlight cached blocks"));

        hiddenDocument.findBlockByNumber(2).setVisible(true);
        highlighter.blocks = 0;
        highlighter.refreshVisibleBlocks();
        check(highlighter.blocks == 1,
              QStringLiteral("a newly visible block inside the same range is highlighted once"));

        highlighter.setThemeWithoutRehighlight(SuEditorTheme::light());
        highlighter.blocks = 0;
        highlighter.refreshVisibleBlocks();
        check(highlighter.blocks == 3, QStringLiteral("a theme change invalidates every cached visible block"));
    }

    // A real editor always has a document layout; contentsChange is only emitted when one exists.
    {
        QTextDocument editDocument;
        editDocument.setPlainText(QStringLiteral("zero\none"));
        SuPlainTextViewer editViewer;
        editViewer.setDocument(&editDocument);
        CountingHighlighter highlighter { &editDocument };
        highlighter.setViewportBlockRange(0, 1);
        highlighter.blocks = 0;
        highlighter.refreshVisibleBlocks();
        check(highlighter.blocks == 2, QStringLiteral("the editor-document viewport formats both visible blocks"));
        QTextCursor cursor { &editDocument };
        cursor.insertText(QStringLiteral("x"));
        highlighter.blocks = 0;
        highlighter.refreshVisibleBlocks();
        check(highlighter.blocks == 2,
              QStringLiteral("a text edit invalidates the cached visible blocks; got %1").arg(highlighter.blocks));
    }

    const QFont fixedFont = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    check(viewer.font().family() == fixedFont.family(),
          QStringLiteral("a viewer that was never given a font uses the system fixed font"));
    check(document.defaultFont().family() == fixedFont.family(),
          QStringLiteral("the bound document is laid out with the viewer's font"));
    check(!viewer.isCurrentLineHighlighted(), QStringLiteral("the current line is not highlighted by default"));
    check(edit->extraSelections().isEmpty(), QStringLiteral("an unconfigured viewer adds no decoration"));

    auto* gutter = edit->findChild<QWidget*>(QStringLiteral("suLineNumberArea"));
    const int baseViewportLeft = edit->viewport()->geometry().left();
    check(!viewer.lineNumbersVisible(), QStringLiteral("line numbers are hidden by default"));
    check(gutter && gutter->isHidden(), QStringLiteral("the hidden gutter has no visible area"));
    check(edit->viewport()->geometry().left() == baseViewportLeft,
          QStringLiteral("a hidden gutter takes no viewport margin"));

    viewer.setLineNumbersVisible(true);
    QCoreApplication::processEvents();
    check(viewer.lineNumbersVisible(), QStringLiteral("the line-number gutter can be enabled"));
    check(gutter && !gutter->isHidden() && gutter->width() > 0,
          QStringLiteral("the enabled gutter has a visible width"));
    check(edit->viewport()->geometry().left() > baseViewportLeft,
          QStringLiteral("the gutter reserves a viewport margin"));

    viewer.setLineNumbersVisible(false);
    QCoreApplication::processEvents();
    check(!viewer.lineNumbersVisible() && gutter && gutter->isHidden(),
          QStringLiteral("the line-number gutter can be disabled again"));
    check(edit->viewport()->geometry().left() <= baseViewportLeft,
          QStringLiteral("disabling the gutter releases the margin"));

    // The standard text context menu gets codicons and is announced before it is returned,
    // so a host can inject its own actions.
    QMenu* announcedMenu = nullptr;
    QObject::connect(&viewer, &SuTextViewer::contextMenuAboutToShow, &viewer, [&announcedMenu](QMenu* menu)
    {
        announcedMenu = menu;
    });
    QMenu* contextMenu = viewer.createContextMenu();
    check(contextMenu != nullptr && announcedMenu == contextMenu,
          QStringLiteral("creating the context menu announces it before returning"));
    if (contextMenu)
    {
        const auto actionFor = [contextMenu](const QString& objectName) -> QAction*
        {
            for (QAction* action : contextMenu->actions())
            {
                if (action->objectName() == objectName)
                {
                    return action;
                }
            }
            return nullptr;
        };
        struct Entry
        {
            QString objectName;
            QLatin1String icon;
        };
        const Entry entries[] = {
            { QStringLiteral("edit-undo"), SuIconNames::Undo },
            { QStringLiteral("edit-redo"), SuIconNames::Redo },
            { QStringLiteral("edit-cut"), SuIconNames::Cut },
            { QStringLiteral("edit-copy"), SuIconNames::Copy },
            { QStringLiteral("edit-paste"), SuIconNames::Paste },
            { QStringLiteral("edit-delete"), SuIconNames::Trash },
            { QStringLiteral("select-all"), SuIconNames::SelectAll },
        };
        for (const Entry& entry : entries)
        {
            QAction* action = actionFor(entry.objectName);
            check(action != nullptr && !action->icon().isNull(),
                  QStringLiteral("the context menu action %1 has an icon").arg(entry.objectName));
            if (action)
            {
                check(action->icon().pixmap(16, 16).toImage() == SuIcons::icon(entry.icon).pixmap(16, 16).toImage(),
                      QStringLiteral("%1 uses the codicon %2").arg(entry.objectName, entry.icon));
            }
        }
        delete contextMenu;
    }

    QFont custom = viewer.font();
    custom.setFamily(QStringLiteral("Courier"));
    viewer.setFont(custom);
    check(viewer.font().family() == QStringLiteral("Courier"), QStringLiteral("setFont replaces the default"));
    check(document.defaultFont().family() == QStringLiteral("Courier"),
          QStringLiteral("setFont reaches the document layout font"));

    QTextCursor cursor { &document };
    cursor.setPosition(document.findBlockByNumber(1).position());
    viewer.setTextCursor(cursor);

    const SuEditorTheme lineTheme = SuEditorTheme::light();
    viewer.setEditorTheme(lineTheme);
    viewer.setCurrentLineHighlighted(true);
    check(viewer.isCurrentLineHighlighted(), QStringLiteral("the highlight can be turned on"));
    QList<QTextEdit::ExtraSelection> selections = edit->extraSelections();
    check(selections.size() == 1, QStringLiteral("one extra selection draws the current line"));
    if (!selections.isEmpty())
    {
        check(selections.constFirst().cursor.blockNumber() == 1,
              QStringLiteral("the selection covers the cursor's block"));
        check(selections.constFirst().format.property(QTextFormat::FullWidthSelection).toBool(),
              QStringLiteral("the highlight spans the full line width"));
        check(selections.constFirst().format.background().style() != Qt::NoBrush,
              QStringLiteral("the highlight has a background brush"));
        check(selections.constFirst().format.background().color() == lineTheme.currentLine(),
              QStringLiteral("the current line uses the theme's currentLine color"));
    }

    cursor.setPosition(document.findBlockByNumber(2).position());
    viewer.setTextCursor(cursor);
    selections = edit->extraSelections();
    check(!selections.isEmpty() && selections.constFirst().cursor.blockNumber() == 2,
          QStringLiteral("the highlight follows the cursor"));

    viewer.setCurrentLineHighlighted(false);
    check(edit->extraSelections().isEmpty(), QStringLiteral("turning the highlight off clears it"));

    // Owner-keyed decorations compose with each other and can be cleared independently.
    const int betaStart = document.findBlockByNumber(1).position();
    const int gammaStart = document.findBlockByNumber(2).position();
    SuTextDecoration betaDecoration;
    betaDecoration.start = betaStart;
    betaDecoration.length = 4;
    betaDecoration.background = QColor { Qt::red };
    betaDecoration.foreground = QColor { Qt::blue };
    betaDecoration.underline = SuUnderlineStyle::Single;
    SuTextDecoration gammaDecoration;
    gammaDecoration.start = gammaStart;
    gammaDecoration.length = 5;
    gammaDecoration.background = QColor { Qt::green };
    viewer.setDecorations(QStringLiteral("owner-a"), { betaDecoration });
    viewer.setDecorations(QStringLiteral("owner-b"), { gammaDecoration });

    selections = edit->extraSelections();
    check(selections.size() == 2, QStringLiteral("two owners compose two extra selections"));
    check(!selections.isEmpty() && selections.constFirst().cursor.selectedText() == QStringLiteral("beta"),
          QStringLiteral("the first owner selects its range"));
    if (!selections.isEmpty())
    {
        check(selections.constFirst().format.background().color() == QColor { Qt::red } &&
                  selections.constFirst().format.foreground().color() == QColor { Qt::blue } &&
                  selections.constFirst().format.underlineStyle() == QTextCharFormat::SingleUnderline,
              QStringLiteral("a decoration carries background, foreground and underline"));
    }
    check(selections.size() > 1 && selections.at(1).cursor.selectedText() == QStringLiteral("gamma"),
          QStringLiteral("the second owner keeps its own range"));

    viewer.clearDecorations(QStringLiteral("owner-a"));
    selections = edit->extraSelections();
    check(selections.size() == 1 && selections.constFirst().cursor.selectedText() == QStringLiteral("gamma"),
          QStringLiteral("clearing one owner leaves the other decoration"));
    viewer.clearDecorations(QStringLiteral("owner-b"));
    check(edit->extraSelections().isEmpty(), QStringLiteral("clearing the last owner clears all decorations"));

    // Wave underlines are the diagnostics squiggle; the underline color is independent from the
    // text color so syntax highlighting keeps the glyph color.
    SuTextDecoration waveDecoration;
    waveDecoration.start = betaStart;
    waveDecoration.length = 4;
    waveDecoration.underline = SuUnderlineStyle::Wave;
    waveDecoration.underlineColor = QColor { Qt::red };
    viewer.setDecorations(QStringLiteral("owner-wave"), { waveDecoration });
    selections = edit->extraSelections();
    check(selections.size() == 1, QStringLiteral("a wave decoration is one extra selection"));
    if (!selections.isEmpty())
    {
        check(selections.constFirst().format.underlineStyle() == QTextCharFormat::WaveUnderline,
              QStringLiteral("the wave decoration uses WaveUnderline"));
        check(selections.constFirst().format.underlineColor() == QColor { Qt::red },
              QStringLiteral("the wave decoration carries its underline color"));
        check(selections.constFirst().format.background().style() == Qt::NoBrush,
              QStringLiteral("a wave decoration does not paint a background"));
    }

    // A range with no underlineable text falls back to a full-width line tint.
    SuTextDecoration fullWidthDecoration;
    fullWidthDecoration.start = gammaStart;
    fullWidthDecoration.length = 0;
    fullWidthDecoration.fullWidth = true;
    fullWidthDecoration.background = QColor { 0xd3, 0x2f, 0x2f, 26 };
    viewer.setDecorations(QStringLiteral("owner-full"), { fullWidthDecoration });
    selections = edit->extraSelections();
    check(selections.size() == 2, QStringLiteral("the full-width decoration composes with the wave"));
    bool spansLine = false;
    for (const QTextEdit::ExtraSelection& selection : selections)
    {
        spansLine = spansLine || selection.format.property(QTextFormat::FullWidthSelection).toBool();
    }
    check(spansLine, QStringLiteral("the full-width decoration spans the line"));
    viewer.clearDecorations(QStringLiteral("owner-wave"));
    viewer.clearDecorations(QStringLiteral("owner-full"));

    // The severity column is independent of line numbers and reserves a stable width.
    viewer.setDiagnosticsColumnVisible(true);
    QCoreApplication::processEvents();
    check(viewer.diagnosticsColumnVisible(), QStringLiteral("the diagnostics column can be enabled"));
    check(gutter && !gutter->isHidden() && gutter->width() >= 14,
          QStringLiteral("the diagnostics column reserves gutter width without line numbers"));

    // Only the primary button acts on the gutter: a right or middle click must not place or
    // remove a breakpoint (DBG-004).
    int gutterClicks = 0;
    const auto countGutterClick = [&gutterClicks](int)
    {
        ++gutterClicks;
    };
    const QMetaObject::Connection gutterClickConnection =
        QObject::connect(&viewer, &SuTextViewer::gutterMarkClicked, &viewer, countGutterClick);
    if (gutter)
    {
        const auto pressGutter = [gutter](const QPointF& position, Qt::MouseButton button)
        {
            QMouseEvent press { QEvent::MouseButtonPress, position, position, button, button, Qt::NoModifier };
            QApplication::sendEvent(gutter, &press);
        };
        const QPointF clickPosition { 4.0, 2.0 };
        pressGutter(clickPosition, Qt::LeftButton);
        check(gutterClicks == 1, QStringLiteral("a left click on the diagnostics column reaches the gutter"));
        pressGutter(clickPosition, Qt::RightButton);
        pressGutter(clickPosition, Qt::MiddleButton);
        check(gutterClicks == 1, QStringLiteral("right and middle clicks do not reach the gutter"));
    }
    QObject::disconnect(gutterClickConnection);

    SuGutterMark mark;
    mark.block = 1;
    mark.color = QColor { 0xd3, 0x2f, 0x2f };
    mark.hollow = true;
    mark.toolTip = QStringLiteral("error: beta is broken");
    viewer.setGutterMarks(QStringLiteral("owner-marks"), { mark });
    check(viewer.gutterMarks(QStringLiteral("owner-marks")).size() == 1,
          QStringLiteral("the viewer stores the owner's gutter mark"));
    check(viewer.gutterMarks(QStringLiteral("owner-marks")).constFirst().hollow,
          QStringLiteral("a stale mark stays hollow"));
    viewer.clearGutterMarks(QStringLiteral("owner-marks"));
    check(viewer.gutterMarks(QStringLiteral("owner-marks")).isEmpty(),
          QStringLiteral("clearing an owner removes only its marks"));

    // Line change bars are another owner-keyed gutter projection.
    const SuLineChangeBar addedBar { 1, QColor { 0x2e, 0xa0, 0x43 }, false };
    const SuLineChangeBar deletedBar { 2, QColor { 0xf8, 0x51, 0x49 }, true };
    viewer.setLineChangeBars(QStringLiteral("owner-bars"), { addedBar, deletedBar });
    check(viewer.lineChangeBars(QStringLiteral("owner-bars")).size() == 2,
          QStringLiteral("the viewer stores the owner's line change bars"));
    check(viewer.lineChangeBars(QStringLiteral("owner-bars")).constLast().deletion,
          QStringLiteral("a deletion bar keeps its caret flag"));
    viewer.clearLineChangeBars(QStringLiteral("owner-bars"));
    check(viewer.lineChangeBars(QStringLiteral("owner-bars")).isEmpty(),
          QStringLiteral("clearing an owner removes only its change bars"));

    // Inline annotations (VCS annotate) add a left column with a hover tooltip.
    const int widthBeforeAnnotations = gutter ? gutter->width() : 0;
    const SuInlineAnnotation annotation { QStringLiteral("abc1234 Alice 2026-11-28"),
                                          QStringLiteral("commit abc1234: the first line") };
    auto* annotationEdit = qobject_cast<QPlainTextEdit*>(viewer.inputWidget());
    const int topBlock = annotationEdit ? annotationEdit->cursorForPosition(QPoint { 0, 0 }).blockNumber() : 0;
    viewer.setInlineAnnotations(QStringLiteral("owner-annotate"), { { topBlock, annotation } });
    check(viewer.inlineAnnotations(QStringLiteral("owner-annotate")).size() == 1,
          QStringLiteral("the viewer stores the owner's inline annotations"));
    QCoreApplication::processEvents();
    check(gutter && gutter->width() > widthBeforeAnnotations,
          QStringLiteral("the annotation column widens the gutter"));
    if (gutter)
    {
        const QPoint local { 4, 2 };
        QHelpEvent annotationHelp { QEvent::ToolTip, local, gutter->mapToGlobal(local) };
        QApplication::sendEvent(gutter, &annotationHelp);
        check(QToolTip::text() == annotation.toolTip,
              QStringLiteral("hovering the annotation column shows its commit tooltip; got: %1").arg(QToolTip::text()));
        QToolTip::hideText();
    }
    viewer.clearInlineAnnotations(QStringLiteral("owner-annotate"));
    check(viewer.inlineAnnotations(QStringLiteral("owner-annotate")).isEmpty(),
          QStringLiteral("clearing an owner removes its inline annotations"));
    QCoreApplication::processEvents();
    check(gutter && gutter->width() == widthBeforeAnnotations,
          QStringLiteral("clearing the annotations restores the gutter width; got %1 vs %2")
              .arg(gutter ? gutter->width() : -1)
              .arg(widthBeforeAnnotations));
    viewer.setDiagnosticsColumnVisible(false);
    check(!viewer.diagnosticsColumnVisible() && gutter && gutter->isHidden(),
          QStringLiteral("disabling the diagnostics column releases the gutter again"));

    // Tooltip handlers are called in descending priority; returning false falls through.
    QStringList toolTipCalls;
    viewer.addToolTipHandler(QStringLiteral("low"), 0, [&toolTipCalls](const QPoint&, const QPoint&)
    {
        toolTipCalls.append(QStringLiteral("low"));
        return true;
    });
    viewer.addToolTipHandler(QStringLiteral("high"), 100, [&toolTipCalls](const QPoint&, const QPoint&)
    {
        toolTipCalls.append(QStringLiteral("high"));
        return false;
    });
    QHelpEvent help { QEvent::ToolTip, QPoint { 10, 10 }, viewer.viewportWidget()->mapToGlobal(QPoint { 10, 10 }) };
    QCoreApplication::sendEvent(viewer.viewportWidget(), &help);
    check(toolTipCalls == QList<QString> { QStringLiteral("high"), QStringLiteral("low") },
          QStringLiteral("the high-priority tooltip handler runs first and can fall through"));
    viewer.removeToolTipHandler(QStringLiteral("high"));
    toolTipCalls.clear();
    QCoreApplication::sendEvent(viewer.viewportWidget(), &help);
    check(toolTipCalls == QList<QString> { QStringLiteral("low") },
          QStringLiteral("removing a tooltip handler restores the remaining chain"));
    viewer.removeToolTipHandler(QStringLiteral("low"));

    // A theme switch repolishes the viewer with a burst of palette/style events. A visible
    // viewer repairs once for the whole burst; a hidden tab waits until it is shown.
    int paletteSignals = 0;
    QObject::connect(&viewer, &SuTextViewer::paletteChanged, &viewer, [&paletteSignals]()
    {
        ++paletteSignals;
    });
    viewer.show();
    QCoreApplication::processEvents();
    paletteSignals = 0;
    for (const QEvent::Type type : { QEvent::PaletteChange, QEvent::StyleChange, QEvent::StyleChange })
    {
        QEvent event { type };
        QCoreApplication::sendEvent(&viewer, &event);
    }
    QCoreApplication::processEvents();
    check(paletteSignals == 1, QStringLiteral("a burst of theme events notifies decoration owners once"));

    SuPlainTextViewer hiddenViewer;
    QTextDocument hiddenDocument;
    hiddenViewer.setDocument(&hiddenDocument);
    int hiddenSignals = 0;
    QObject::connect(&hiddenViewer, &SuTextViewer::paletteChanged, &hiddenViewer, [&hiddenSignals]()
    {
        ++hiddenSignals;
    });
    QEvent hiddenPalette { QEvent::PaletteChange };
    QCoreApplication::sendEvent(&hiddenViewer, &hiddenPalette);
    QCoreApplication::processEvents();
    check(hiddenSignals == 0, QStringLiteral("a hidden viewer defers the theme repair"));
    hiddenViewer.show();
    QCoreApplication::processEvents();
    check(hiddenSignals == 1, QStringLiteral("showing a hidden viewer flushes the deferred repair once"));

    // Centering: the revealed line sits in the middle of the viewport, not at its edge.
    QTextDocument longDocument;
    QStringList lines;
    for (int i = 0; i < 200; ++i)
    {
        lines.append(QStringLiteral("line %1").arg(i));
    }
    longDocument.setPlainText(lines.join(QLatin1Char { '\n' }));
    SuPlainTextViewer longViewer;
    longViewer.setDocument(&longDocument);
    longViewer.resize(480, 200);
    longViewer.show();
    QCoreApplication::processEvents();

    QTextCursor centerCursor { &longDocument };
    centerCursor.setPosition(longDocument.findBlockByNumber(150).position());
    longViewer.setTextCursor(centerCursor);
    longViewer.centerCursor();
    QCoreApplication::processEvents();

    const int viewportMiddle = longViewer.viewportWidget()->height() / 2;
    const int cursorMiddle = longViewer.cursorRect().center().y();
    check(qAbs(cursorMiddle - viewportMiddle) < longViewer.viewportWidget()->height() / 4,
          QStringLiteral("centerCursor puts the cursor line near the vertical middle"));

    // --- The inline fold preview tooltip ---------------------------------------------------
    QTextDocument foldDocument;
    foldDocument.setPlainText(QStringLiteral("void demo() {\n    int value = 1;\n    return;\n}\n"));
    SuPlainTextViewer foldViewer;
    foldViewer.setDocument(&foldDocument);
    foldViewer.resize(480, 200);
    foldViewer.show();
    QCoreApplication::processEvents();

    int previewCalls = 0;
    foldViewer.setFoldPreviewHighlighter([&previewCalls](const QString& text)
    {
        ++previewCalls;
        const int start = text.indexOf(QStringLiteral("int"));
        return SuTextHighlightSpans { SuTextHighlightSpan { start, 3, SuHighlightRole::Type } };
    });

    SuFoldMarker foldMarker;
    foldMarker.block = 0;
    foldMarker.collapsed = true;
    foldMarker.start = 12;
    foldMarker.endBlock = 3;
    foldViewer.setFoldMarkers({ foldMarker });
    QCoreApplication::processEvents();

    auto* foldPlaceholder = foldViewer.findChild<QWidget*>(QStringLiteral("suFoldPlaceholder"));
    check(foldPlaceholder != nullptr, QStringLiteral("a collapsed braced fold gets the inline placeholder"));

    const auto hover = [](QWidget* widget)
    {
        if (!widget)
        {
            return QString {};
        }
        const QPoint local { 4, 4 };
        QHelpEvent helpEvent { QEvent::ToolTip, local, widget->mapToGlobal(local) };
        QApplication::sendEvent(widget, &helpEvent);
        const QString text = QToolTip::text();
        QToolTip::hideText();
        return text;
    };
    const QString foldTip = hover(foldPlaceholder);
    const SuEditorTheme foldTheme = SuEditorTheme::fromPalette(foldViewer.palette());
    check(previewCalls == 1, QStringLiteral("the preview highlighter runs only when the tooltip is shown"));
    check(tooltipText(foldTip).contains(QStringLiteral("    int value = 1;")),
          QStringLiteral("the fold tooltip keeps the source indentation"));
    check(foldTip.contains(QStringLiteral("color:%1").arg(foldTheme.color(SuHighlightRole::Type).name())),
          QStringLiteral("the fold tooltip colours the hidden code; got: %1").arg(foldTip));
    foldViewer.setFoldMarkers({ foldMarker });
    QCoreApplication::processEvents();
    check(foldPlaceholder && !hover(foldPlaceholder).isEmpty() && previewCalls == 1,
          QStringLiteral("a second hover reuses the cached preview"));

    // A fold that hides its last line (comment paragraphs, YAML indentation folds) previews
    // through that line too; the old preview stopped one line early and dropped it.
    QTextDocument lastLineDocument;
    lastLineDocument.setPlainText(QStringLiteral("void demo() {\n    int first = 1;\n    int last = 2;\n}\n"));
    SuPlainTextViewer lastLineViewer;
    lastLineViewer.setDocument(&lastLineDocument);
    lastLineViewer.resize(480, 200);
    lastLineViewer.show();
    QCoreApplication::processEvents();
    SuFoldMarker lastLineMarker;
    lastLineMarker.block = 0;
    lastLineMarker.collapsed = true;
    lastLineMarker.start = 12;
    lastLineMarker.endBlock = 2;
    lastLineMarker.keepLastLine = false;
    lastLineViewer.setFoldMarkers({ lastLineMarker });
    QCoreApplication::processEvents();
    auto* lastLinePlaceholder = lastLineViewer.findChild<QWidget*>(QStringLiteral("suFoldPlaceholder"));
    check(lastLinePlaceholder != nullptr, QStringLiteral("a fold that hides its last line gets a placeholder"));
    check(tooltipText(hover(lastLinePlaceholder)).contains(QStringLiteral("    int last = 2;")),
          QStringLiteral("the fold tooltip includes the last hidden line"));

    // The tooltip keeps the role's weight and the editor's code font: a bold role gets
    // font-weight:bold and the <pre> wrapper names the viewer's font family.
    SuEditorTheme boldTheme = SuEditorTheme::fromPalette(foldViewer.palette());
    SuEditorThemeStyle boldStyle = boldTheme.style(SuHighlightRole::Type);
    boldStyle.bold = true;
    boldTheme.setStyle(SuHighlightRole::Type, boldStyle);
    foldViewer.setEditorTheme(boldTheme);
    const QString boldTip = hover(foldPlaceholder);
    const QString viewerFamily = foldViewer.font().family();
    check(boldTip.contains(QStringLiteral("font-weight:bold")),
          QStringLiteral("a bold syntax role keeps its weight in the fold tooltip; got: %1").arg(boldTip));
    check(boldTip.contains(QStringLiteral("font-family:&quot;%1&quot;").arg(viewerFamily)),
          QStringLiteral("the fold tooltip uses the viewer's font family; got: %1").arg(boldTip));

    // A font switch invalidates the cached preview so the tooltip follows the new code font.
    QFont switchedFont = foldViewer.font();
    switchedFont.setFamily(QStringLiteral("Courier"));
    foldViewer.setFont(switchedFont);
    const QString switchedTip = hover(foldPlaceholder);
    check(switchedTip.contains(QStringLiteral("font-family:&quot;Courier&quot;")),
          QStringLiteral("changing the viewer font rebuilds the fold tooltip; got: %1").arg(switchedTip));

    // A document edit invalidates the cached HTML; the next placeholder pass rebuilds it.
    QTextCursor editCursor { &foldDocument };
    editCursor.setPosition(foldDocument.findBlockByNumber(1).position());
    editCursor.movePosition(QTextCursor::EndOfBlock);
    editCursor.insertText(QStringLiteral(" // note"));
    QCoreApplication::processEvents();
    foldViewer.setFoldMarkers({ foldMarker });
    QCoreApplication::processEvents();
    check(!hover(foldPlaceholder).isEmpty() && previewCalls >= 2,
          QStringLiteral("editing the document rebuilds the fold preview"));

    // Tabs are expanded with the viewer's tab width so indentation survives in the tooltip.
    QTextDocument tabDocument;
    tabDocument.setPlainText(QStringLiteral("void demo() {\n\tint value = 1;\n}\n"));
    SuPlainTextViewer tabViewer;
    tabViewer.setDocument(&tabDocument);
    tabViewer.resize(480, 200);
    tabViewer.setTabStopDistance(QFontMetricsF { tabViewer.font() }.horizontalAdvance(QLatin1Char { ' ' }) * 4);
    tabViewer.show();
    QCoreApplication::processEvents();

    SuFoldMarker tabMarker;
    tabMarker.block = 0;
    tabMarker.collapsed = true;
    tabMarker.start = 12;
    tabMarker.endBlock = 2;
    tabViewer.setFoldMarkers({ tabMarker });
    QCoreApplication::processEvents();
    auto* tabPlaceholder = tabViewer.findChild<QWidget*>(QStringLiteral("suFoldPlaceholder"));
    check(tabPlaceholder != nullptr, QStringLiteral("the tab-indented fold gets an inline placeholder"));
    check(tooltipText(hover(tabPlaceholder)).contains(QStringLiteral("    int value = 1;")),
          QStringLiteral("a tab is expanded to the viewer's tab width in the fold tooltip"));

    // A folded block comment ends before its closing `*/`; the highlighter's slice must include
    // the trailing context, otherwise the comment body is parsed as C++ and coloured as code.
    QTextDocument commentDocument;
    commentDocument.setPlainText(QStringLiteral("/*\n * hidden\n */\nint after = 1;\n"));
    SuPlainTextViewer commentViewer;
    commentViewer.setDocument(&commentDocument);
    commentViewer.resize(480, 200);
    commentViewer.show();
    QCoreApplication::processEvents();
    QString highlightedSlice;
    commentViewer.setFoldPreviewHighlighter([&highlightedSlice](const QString& text)
    {
        highlightedSlice = text;
        return SuTextHighlightSpans {};
    });
    SuFoldMarker commentMarker;
    commentMarker.block = 0;
    commentMarker.collapsed = true;
    commentMarker.start = 0;
    commentMarker.endBlock = 2;
    commentMarker.keepLastLine = true;
    commentViewer.setFoldMarkers({ commentMarker });
    QCoreApplication::processEvents();
    auto* commentPlaceholder = commentViewer.findChild<QWidget*>(QStringLiteral("suFoldPlaceholder"));
    check(commentPlaceholder != nullptr, QStringLiteral("a folded block comment gets a placeholder"));
    check(!hover(commentPlaceholder).isEmpty(), QStringLiteral("the block-comment fold shows a tooltip"));
    check(highlightedSlice.contains(QStringLiteral("*/")),
          QStringLiteral("the fold-preview highlighter sees the comment's closing context"));

    // The preview is bounded by the available tooltip height, not by a fixed line count.
    QStringList longLines { QStringLiteral("void demo() {") };
    for (int index = 0; index < 80; ++index)
    {
        longLines.append(QStringLiteral("    int value%1 = %1;").arg(index));
    }
    longLines.append(QStringLiteral("}"));
    QTextDocument longFoldDocument;
    longFoldDocument.setPlainText(longLines.join(QLatin1Char { '\n' }));
    SuPlainTextViewer longFoldViewer;
    longFoldViewer.setDocument(&longFoldDocument);
    longFoldViewer.resize(720, 400);
    longFoldViewer.show();
    longFoldViewer.setFoldPreviewHighlighter([](const QString& text)
    {
        const int start = text.indexOf(QStringLiteral("int"));
        return start < 0 ? SuTextHighlightSpans {} :
                           SuTextHighlightSpans { SuTextHighlightSpan { start, 3, SuHighlightRole::Type } };
    });
    QCoreApplication::processEvents();

    SuFoldMarker longMarker;
    longMarker.block = 0;
    longMarker.collapsed = true;
    longMarker.start = 12;
    longMarker.endBlock = 81;
    longFoldViewer.setFoldMarkers({ longMarker });
    QCoreApplication::processEvents();
    auto* longPlaceholder = longFoldViewer.findChild<QWidget*>(QStringLiteral("suFoldPlaceholder"));
    check(longPlaceholder != nullptr, QStringLiteral("the long fold gets an inline placeholder"));
    const QString longTip = tooltipText(hover(longPlaceholder));
    const QStringList longPreview = longTip.split(QLatin1Char { '\n' });
    const bool moreLines = !longPreview.isEmpty() && longPreview.last().startsWith(QChar { 0x2026 });
    int shownLines = longPreview.size() - (moreLines ? 1 : 0);
    const int screenHeight = longFoldViewer.screen() ? longFoldViewer.screen()->availableGeometry().height() : 600;
    check(shownLines > 12 || screenHeight < 400,
          QStringLiteral("the fold preview uses the available height instead of a 12-line cap; got %1 lines")
              .arg(shownLines));
    check(moreLines, QStringLiteral("a longer fold marks that more lines follow"));
    check(longTip.contains(QStringLiteral("    int value")),
          QStringLiteral("the long fold preview keeps the indentation too"));

    return failures == 0 ? 0 : 1;
}
