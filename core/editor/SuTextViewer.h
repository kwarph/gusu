// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuEditorTheme.h"
#include "SuGlobal.h"
#include "SuTextHighlight.h"

#include <QColor>
#include <QFont>
#include <QHash>
#include <QList>
#include <QPair>
#include <QPoint>
#include <QRect>
#include <QString>
#include <QTextCursor>
#include <QWidget>

#include <functional>

QT_BEGIN_NAMESPACE

class QMenu;

class QTextDocument;
struct SuFoldMarker;

/**
 * @struct SuViewerState
 * @brief The scroll position of a text viewer, as saved in the view's session state.
 *
 * @details The vertical position is a block number plus an offset inside that block rather than
 * a scrollbar value, so it survives a different viewport height or font. A firstBlock of -1
 * means "no position was ever recorded".
 */
struct SuViewerState
{
    int firstBlock { -1 };
    int blockOffset { 0 };
    int horizontalOffset { 0 };
};

/**
 * @enum SuUnderlineStyle
 * @brief The underline a text decoration draws under its range.
 *
 * @details Single is the neutral marker; Wave is the diagnostics squiggle (the Problems
 * projection uses it for every severity and for stale records); Dotted is an optional weaker
 * marker available to other owners. None leaves the text untouched.
 */
enum class SuUnderlineStyle
{
    None,
    Single,
    Wave,
    Dotted
};

/**
 * @struct SuTextDecoration
 * @brief One owner-supplied range decoration drawn over the text.
 *
 * @details `start`/`length` are UTF-16 positions in the bound QTextDocument. An invalid color
 * leaves that aspect unchanged. `fullWidth` paints the whole line that contains `start` and
 * ignores `length`; the viewer uses it for a diagnostic that has no underlineable range.
 * Decorations are presentation only and never edit the document.
 */
struct SuTextDecoration
{
    int start { 0 };
    int length { 0 };
    QColor background;
    QColor foreground;
    SuUnderlineStyle underline { SuUnderlineStyle::None };
    QColor underlineColor;
    bool fullWidth { false };
};

/**
 * @struct SuGutterMark
 * @brief One severity token in the leftmost gutter column.
 *
 * @details The viewer only draws the token; the meaning, color, icon and tooltip are the
 * owner's. `block` is a QTextBlock number. When `icon` names a bundled codicon the viewer
 * paints a 12 px glyph tinted with `color` (or `size` px when set); otherwise it keeps the
 * legacy dot/ring. `hollow` fades the token (a stale diagnostic) and draws a ring for a mark
 * without an icon. Hidden blocks are skipped by the paint loop.
 */
struct SuGutterMark
{
    int block { 0 };
    QColor color;
    bool hollow { false };
    QString toolTip;
    /// Optional codicon file stem, for example `error-compact`; empty keeps the dot.
    QString icon;
    /// Glyph side in px; 0 keeps the 12 px default. Breakpoints ask for 16 px so the gutter
    /// token matches the Break Points view icon.
    int size { 0 };
};

/**
 * @struct SuInlineAnnotation
 * @brief One owner's text next to a block in the gutter's annotation column.
 *
 * @details VCS annotate feeds this with ``short hash author date`` per line; the viewer elides
 * the text to the column width and shows ``toolTip`` on hover. The column only appears while at
 * least one owner has annotations.
 */
struct SuInlineAnnotation
{
    QString text;
    QString toolTip;
};

/**
 * @struct SuLineChangeBar
 * @brief One line-level change marker in the gutter.
 *
 * @details The viewer only paints; the owner decides the meaning and the color. @c block is a
 * QTextBlock number, @c color is the accent and @c deletion asks for a small caret instead of a
 * full-height bar, so a removed line can be anchored at the line where it used to be.
 */
struct SuLineChangeBar
{
    int block { 0 };
    QColor color;
    bool deletion { false };
};

/**
 * @enum SuOverviewKind
 * @brief What an overview-ruler mark represents.
 *
 * @details The order is the priority: a block with more than one kind draws the highest one,
 * matching the left gutter's "most severe wins" rule. Occurrence is the weakest because it is
 * the most transient source (it follows the caret).
 */
enum class SuOverviewKind
{
    Occurrence,
    Search,
    Note,
    Info,
    Warning,
    Error
};

/**
 * @struct SuOverviewMark
 * @brief One owner-supplied mark in the editor's right-side overview ruler.
 *
 * @details @c block is a QTextBlock number, so marks survive folding and scrolling: the ruler
 * positions them by their line's share of the whole document, not by the visible viewport.
 * The color is baked by the owner (diagnostics keep their fixed severity color; search uses
 * the palette highlight; occurrences use the neutral mid color) because the viewer has no
 * theme. @c faded draws the mark translucent, which is how a diagnostic published for an
 * older buffer revision stays identifiable. Owners publish marks through
 * SuTextViewer::setOverviewMarks(); the viewer merges the owners by kind priority.
 */
struct GUSU_EXPORT SuOverviewMark
{
    int block { 0 };
    SuOverviewKind kind { SuOverviewKind::Occurrence };
    QColor color;
    QString toolTip;
    bool faded { false };
    /// Character offset of the range the mark was published for; -1 falls back to the block
    /// start. A click reveals this position, so clicking an occurrence mark keeps the caret
    /// inside the symbol and the occurrence highlighting stays visible.
    int position { -1 };
};

/// A viewport tooltip handler. Returning true consumes the event.
using SuToolTipHandler = std::function<bool(const QPoint& viewportPosition, const QPoint& globalPosition)>;

/**
 * @class SuTextViewer
 * @brief The widget that presents and edits a QTextDocument.
 *
 * @details SuTextEditor talks to the text through this interface only, so the QPlainTextEdit
 * implementation can be replaced without touching the document layer or the language services.
 * Implementations are widgets because the view has to put them in its layout; they borrow the
 * document and never own it (see SuDocument).
 */
class GUSU_EXPORT SuTextViewer : public QWidget
{
    Q_OBJECT
public:
    explicit SuTextViewer(QWidget* parent = nullptr);
    ~SuTextViewer() override;

    /// Binds @p document, which must outlive the viewer. Null detaches the current document.
    virtual void setDocument(QTextDocument* document) = 0;
    virtual QTextDocument* document() const = 0;

    virtual QTextCursor textCursor() const = 0;
    virtual void setTextCursor(const QTextCursor& cursor) = 0;

    virtual void undo() = 0;
    virtual void redo() = 0;
    virtual void cut() = 0;
    virtual void copy() = 0;
    virtual void paste() = 0;
    virtual void selectAll() = 0;
    virtual void deleteSelection() = 0;

    virtual bool canPaste() const = 0;
    virtual bool hasSelection() const = 0;
    virtual bool isUndoAvailable() const = 0;
    virtual bool isRedoAvailable() const = 0;

    virtual bool isReadOnly() const = 0;
    virtual void setReadOnly(bool readOnly) = 0;

    /**
     * @brief The document character offset at @p viewportPosition.
     * @details The point uses the viewport widget's coordinate system, which is what mouse
     * and tooltip events deliver. The result is clamped to the document.
     */
    virtual int positionAt(const QPoint& viewportPosition) const = 0;

    /// The widget that receives key events (the wrapped edit, not the viewer itself).
    virtual QWidget* inputWidget() const = 0;

    /// The widget that receives mouse and tooltip events (the viewport).
    virtual QWidget* viewportWidget() const = 0;

    /// The cursor rectangle in viewport coordinates; map it for popup placement.
    virtual QRect cursorRect() const = 0;

    /// How the caret is drawn: the native thin line, or a filled block over the character.
    enum class SuCursorStyle
    {
        Line,
        Block
    };

    /**
     * @brief Changes the caret shape.
     * @details A block style hides the native caret and draws an inverted character cell while
     * the viewer has focus. The default is the native line, so a viewer that does not implement
     * this API is unaffected. Vim mode uses Block for Normal/Visual/OperatorPending and Line
     * for Insert/Replace.
     */
    virtual void setCursorStyle(SuCursorStyle style)
    {
        Q_UNUSED(style);
    }
    virtual SuCursorStyle cursorStyle() const
    {
        return SuCursorStyle::Line;
    }

    /**
     * @brief The character cell under the caret in viewport coordinates.
     * @details The block cursor paints this rectangle. The default is cursorRect(), which is
     * the right fallback for a viewer that only knows the thin caret.
     */
    virtual QRect cursorCellRect() const
    {
        return cursorRect();
    }

    virtual void setFont(const QFont& font) = 0;

    /// Applies the editor theme's background/foreground/selection colors to the view.
    virtual void setEditorTheme(const SuEditorTheme& theme)
    {
        Q_UNUSED(theme);
    }

    /// The font the text is currently drawn with; the plain viewer defaults to the system's
    /// fixed font, so a reader that never sets one still gets monospace.
    virtual QFont font() const = 0;

    virtual void setTabStopDistance(qreal distance) = 0;

    /**
     * @brief Highlights the line of the text cursor.
     * @details The viewer draws a translucent full-width background on the cursor's block, in a
     * color derived from its palette, and follows cursor moves and palette changes. The default
     * is off: the editor turns it on, a read-only output view leaves it off.
     */
    virtual void setCurrentLineHighlighted(bool highlighted) = 0;

    virtual bool isCurrentLineHighlighted() const = 0;

    /// Shows or hides the line-number gutter; viewers default to hidden.
    virtual void setLineNumbersVisible(bool visible) = 0;

    virtual bool lineNumbersVisible() const = 0;

    /// A per-block override for the gutter line numbers. An empty string draws no number,
    /// which is how a diff pane hides the blank padding rows.
    using SuLineNumberLabelProvider = std::function<QString(int blockNumber)>;
    virtual void setLineNumberLabelProvider(SuLineNumberLabelProvider provider)
    {
        Q_UNUSED(provider)
    }

    /// The gutter label for @p blockNumber; defaults to the 1-based block number.
    virtual QString lineNumberLabel(int blockNumber) const
    {
        return QString::number(blockNumber + 1);
    }

    /// A minimum width for the line-number column, in characters; 0 keeps the automatic width.
    /// A two-column unified diff sets this so its "old new" labels are not clipped.
    virtual void setLineNumberWidthHint(int characters)
    {
        Q_UNUSED(characters)
    }

    /**
     * @brief Replaces the decorations owned by @p owner.
     * @details Owners are independent: the current line, find hits and diagnostics each use a
     * stable key, and one owner replacing its list cannot erase another owner's decorations.
     */
    virtual void setDecorations(const QString& owner, const QList<SuTextDecoration>& decorations) = 0;

    /// Removes the decorations owned by @p owner.
    virtual void clearDecorations(const QString& owner) = 0;

    /// The decorations currently owned by @p owner (empty when the owner has none).
    virtual QList<SuTextDecoration> decorations(const QString& owner) const
    {
        Q_UNUSED(owner)
        return {};
    }

    /**
     * @brief Replaces the gutter marks owned by @p owner.
     * @details Marks are per QTextBlock and are painted in the leftmost gutter column. Owners
     * compose the same way decorations do; the diagnostics projection is the only current
     * owner. The column width is reserved by setDiagnosticsColumnVisible().
     */
    virtual void setGutterMarks(const QString& owner, const QList<SuGutterMark>& marks);

    /// The gutter marks currently owned by @p owner (empty for a viewer that stores none).
    virtual QList<SuGutterMark> gutterMarks(const QString& owner) const;

    /// Removes the gutter marks owned by @p owner.
    virtual void clearGutterMarks(const QString& owner);

    /// Replaces the inline annotation column owned by @p owner; the viewer only paints it.
    virtual void setInlineAnnotations(const QString& owner, const QHash<int, SuInlineAnnotation>& annotations)
    {
        Q_UNUSED(owner)
        Q_UNUSED(annotations)
    }

    /// Removes the inline annotations owned by @p owner.
    virtual void clearInlineAnnotations(const QString& owner)
    {
        Q_UNUSED(owner)
    }

    /// The annotations owned by @p owner (empty for a viewer that stores none).
    virtual QHash<int, SuInlineAnnotation> inlineAnnotations(const QString& owner) const
    {
        Q_UNUSED(owner)
        return {};
    }

    /// Replaces the line change bars owned by @p owner; the viewer only paints them.
    virtual void setLineChangeBars(const QString& owner, const QList<SuLineChangeBar>& bars)
    {
        Q_UNUSED(owner)
        Q_UNUSED(bars)
    }

    /// The line change bars currently owned by @p owner.
    virtual QList<SuLineChangeBar> lineChangeBars(const QString& owner) const
    {
        Q_UNUSED(owner)
        return {};
    }

    /// Removes the line change bars owned by @p owner.
    virtual void clearLineChangeBars(const QString& owner)
    {
        Q_UNUSED(owner)
    }

    /**
     * @brief Replaces the overview-ruler marks owned by @p owner.
     * @details Owners are independent, like decorations and gutter marks: Problems, Search
     * Results and the cursor occurrences each publish under their own key. The viewer merges
     * the owners by SuOverviewKind priority for display, so one owner replacing its list never
     * erases another owner's marks.
     */
    virtual void setOverviewMarks(const QString& owner, const QList<SuOverviewMark>& marks)
    {
        Q_UNUSED(owner)
        Q_UNUSED(marks)
    }

    /// The overview-ruler marks currently owned by @p owner (empty when none are stored).
    virtual QList<SuOverviewMark> overviewMarks(const QString& owner) const
    {
        Q_UNUSED(owner)
        return {};
    }

    /// Removes the overview-ruler marks owned by @p owner.
    virtual void clearOverviewMarks(const QString& owner)
    {
        Q_UNUSED(owner)
    }

    /**
     * @brief Shows or hides the right-side overview ruler.
     * @details The ruler is hidden by default; the editor turns it on from its settings. A
     * viewer without a ruler ignores the call.
     */
    virtual void setOverviewRulerVisible(bool visible)
    {
        Q_UNUSED(visible)
    }

    virtual bool isOverviewRulerVisible() const
    {
        return false;
    }

    /**
     * @brief Reserves the leftmost gutter column for severity marks.
     * @details Reserving it independently of the marks keeps the line numbers from shifting
     * every time a producer clears and republishes. The console leaves it off.
     */
    virtual void setDiagnosticsColumnVisible(bool visible);

    virtual bool diagnosticsColumnVisible() const;

    /**
     * @brief Registers a viewport tooltip handler under @p owner.
     * @details Handlers are tried in descending @p priority (ties: most recently added first);
     * the first one that returns true consumes the tooltip. A diagnostic handler therefore wins
     * over the language hover without depending on event-filter installation order.
     */
    virtual void addToolTipHandler(const QString& owner, int priority, SuToolTipHandler handler);

    /// Removes the tooltip handler owned by @p owner.
    virtual void removeToolTipHandler(const QString& owner);

    /**
     * @brief Replaces the fold markers the gutter draws.
     * @details A marker exists once per foldable first line; the viewer only draws it and
     * reports clicks, the editor's folding controller owns the state and the visibility. The
     * default does nothing, so a viewer without a gutter keeps working.
     */
    virtual void setFoldMarkers(const QList<SuFoldMarker>& markers);

    /**
     * @brief Supplies syntax roles for the inline fold preview tooltip.
     *
     * @details The viewer builds the hover preview from its hidden blocks; this function gives
     * that text the same colours the editor shows, without the viewer knowing a language or a
     * file path. The editor plugin installs it (the C/C++ editor reuses its snapshot
     * highlighter). The default does nothing, so an unconfigured viewer keeps a plain preview.
     */
    virtual void setFoldPreviewHighlighter(std::function<SuTextHighlightSpans(const QString& text)> highlighter);

    /**
     * @brief Scrolls so the text cursor is vertically centered when the document allows it.
     * @details Near the first or last line the viewport clamps instead; "as centered as
     * possible" is the contract. Navigation results call it so the revealed line is not left at
     * the viewport edge.
     */
    virtual void centerCursor() = 0;

    /// Wraps long lines at the viewport width; off keeps one line per row (console output).
    virtual void setWordWrap(bool wrap) = 0;

    /// True when lines wrap at the viewport width.
    virtual bool wordWrap() const
    {
        return false;
    }

    /**
     * @brief Paints spaces and tabs as visible glyphs instead of blank cells.
     * @details The viewer keeps the text itself unchanged; only its rendering of whitespace is
     * toggled. A viewer that cannot show whitespace keeps the default no-op.
     */
    virtual void setWhitespaceVisible(bool visible)
    {
        Q_UNUSED(visible)
    }

    virtual bool whitespaceVisible() const
    {
        return false;
    }

    /// Scrolls the viewport to the last line without moving the text cursor.
    virtual void scrollToBottom() = 0;

    /**
     * @brief The first and last visible block numbers, or {-1, -1} when no layout exists yet.
     * @details Used by viewport-driven syntax formatting; a large document formats only the
     * blocks the reader can see and keeps the lexer state for the rest.
     */
    virtual QPair<int, int> visibleBlockRange() const
    {
        return { -1, -1 };
    }

    /// True when the last line is visible; an append uses it to follow the output only while
    /// the reader is already at the bottom.
    virtual bool isScrolledToBottom() const = 0;

    virtual SuViewerState viewState() const = 0;
    virtual void restoreViewState(const SuViewerState& state) = 0;

    /**
     * @brief Builds this viewer's context menu, or nullptr when it offers none.
     * @details The caller owns the returned menu. Implementations populate it with their
     * standard actions (undo/redo, clipboard, select all), give them their own icons and emit
     * contextMenuAboutToShow() before returning, so a host such as the console can inject its
     * own actions. contextMenuEvent() uses this method and shows the menu.
     */
    virtual QMenu* createContextMenu()
    {
        return nullptr;
    }

signals:
    /// The visible block range changed (vertical scroll, resize or fold layout).
    void viewportChanged();

    void cursorPositionChanged();
    void textChanged();
    void modificationChanged(bool modified);
    void undoAvailable(bool available);
    void redoAvailable(bool available);
    void selectionChanged();

    /// The gutter's fold marker at @p blockNumber was clicked.
    void foldMarkerClicked(int blockNumber);

    /// The gutter's severity mark at @p blockNumber was clicked.
    void gutterMarkClicked(int blockNumber);

    /// An overview-ruler mark at @p blockNumber was clicked; @p position is the mark's
    /// character offset (or -1 when the owner did not supply one).
    void overviewMarkClicked(int blockNumber, int position);

    /// The palette (and therefore the default decoration colors) changed.
    void paletteChanged();

    /// The viewer built @p menu and is about to show it (or return it to the caller).
    /// Owners may add or remove actions; the menu is owned by the caller of createContextMenu().
    void contextMenuAboutToShow(QMenu* menu);
};

QT_END_NAMESPACE
