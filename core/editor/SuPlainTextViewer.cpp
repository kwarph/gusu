// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuPlainTextViewer.h"

#include "SuFoldingController.h"
#include "SuIconNames.h"
#include "SuIcons.h"
#include "SuOverviewRuler.h"

#include <QcwOverlayScrollBarUtils.h>

#include <QAction>
#include <QContextMenuEvent>
#include <QEvent>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QMenu>
#include <QHash>
#include <QHelpEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPen>
#include <QPolygon>
#include <QPalette>
#include <QPaintEvent>
#include <QPlainTextDocumentLayout>
#include <QMap>
#include <QPlainTextEdit>
#include <QResizeEvent>
#include <QScreen>
#include <QScrollBar>
#include <QSet>
#include <QTextBlock>
#include <QTextCharFormat>
#include <QTextDocument>
#include <QTextEdit>
#include <QTextFormat>
#include <QTextLayout>
#include <QTextOption>
#include <QTimer>
#include <QToolTip>
#include <QVBoxLayout>

#include <algorithm>
#include <functional>
#include <utility>

QT_BEGIN_NAMESPACE

namespace
{

class SuLineNumberArea;
class SuPlainTextEdit;

// A stale diagnostic keeps the icon but fades it, so the severity stays identifiable while
// the buffer has moved on.
constexpr int StaleGutterMarkAlpha = 140;
constexpr int GutterIconSide = 12;
// The severity column keeps a 4 px breathing room on both sides of the 12 px glyph. The icon
// used to sit one pixel from the window edge, which read as cramped next to the perspective
// splitter.
constexpr int DiagnosticsColumnWidth = GutterIconSide + 8;
constexpr int MinInlineAnnotationColumnWidth = 260;
constexpr int MaxInlineAnnotationColumnWidth = 560;
constexpr int WrapGutterGlyphAlpha = 170;

/// The codicon for a QPlainTextEdit standard-context-menu action. Qt sets stable object names
/// on those actions; unknown entries keep whatever icon Qt gave them.
QLatin1String contextMenuIcon(const QString& objectName)
{
    if (objectName == QStringLiteral("edit-undo"))
    {
        return SuIconNames::Undo;
    }
    if (objectName == QStringLiteral("edit-redo"))
    {
        return SuIconNames::Redo;
    }
    if (objectName == QStringLiteral("edit-cut"))
    {
        return SuIconNames::Cut;
    }
    if (objectName == QStringLiteral("edit-copy"))
    {
        return SuIconNames::Copy;
    }
    if (objectName == QStringLiteral("edit-paste"))
    {
        return SuIconNames::Paste;
    }
    if (objectName == QStringLiteral("edit-delete"))
    {
        return SuIconNames::Trash;
    }
    if (objectName == QStringLiteral("select-all"))
    {
        return SuIconNames::SelectAll;
    }
    return {};
}

/// Expands tabs to spaces so the preview keeps the source indentation with a monospace font.
QString expandFoldPreviewTabs(const QString& line, int tabSize)
{
    if (!line.contains(QLatin1Char { '\t' }))
    {
        return line;
    }

    const int size = qMax(1, tabSize);
    QString expanded;
    expanded.reserve(line.size() + size * 4);
    int column = 0;
    for (const QChar character : line)
    {
        if (character == QLatin1Char { '\t' })
        {
            const int spaces = size - (column % size);
            expanded.append(QString(spaces, QLatin1Char { ' ' }));
            column += spaces;
        }
        else
        {
            expanded.append(character);
            ++column;
        }
    }
    return expanded;
}

QString foldPreviewRoleStyle(const SuEditorTheme& theme, SuHighlightRole role)
{
    const QTextCharFormat format = theme.format(role);
    QString style = QStringLiteral("color:%1").arg(format.foreground().color().name());
    if (format.fontWeight() >= QFont::Bold)
    {
        style += QStringLiteral("; font-weight:bold");
    }
    if (format.fontItalic())
    {
        style += QStringLiteral("; font-style:italic");
    }
    return style;
}

/// The <pre> wrapper keeps the tooltip on the editor's code font instead of the widget font.
QString foldPreviewBaseStyle(const QFont& font)
{
    QString style = QStringLiteral("margin:0");
    if (!font.family().isEmpty())
    {
        // The quotes live inside the tooltip's style="..." attribute, so they are entities.
        style += QStringLiteral("; font-family:&quot;%1&quot;").arg(font.family().toHtmlEscaped());
    }
    if (font.pointSizeF() > 0.0)
    {
        style += QStringLiteral("; font-size:%1pt").arg(font.pointSizeF());
    }
    else if (font.pixelSize() > 0)
    {
        style += QStringLiteral("; font-size:%1px").arg(font.pixelSize());
    }
    return style;
}

/// One tooltip line: plain text up to the first role, then one span per role run.
QString foldPreviewLineHtml(const QString& text, const QList<int>& roles, const SuEditorTheme& theme)
{
    QString html;
    int index = 0;
    while (index < text.size())
    {
        const int role = index < roles.size() ? roles.at(index) : -1;
        int end = index + 1;
        while (end < text.size() && (end < roles.size() ? roles.at(end) : -1) == role)
        {
            ++end;
        }

        const QString part = text.mid(index, end - index).toHtmlEscaped();
        if (role < 0)
        {
            html += part;
        }
        else
        {
            html += QStringLiteral("<span style=\"%1\">%2</span>")
                        .arg(foldPreviewRoleStyle(theme, static_cast<SuHighlightRole>(role)), part);
        }
        index = end;
    }
    return html;
}

/// The inline "..." of a collapsed fold; clicking it unfolds the range and hovering previews
/// the hidden lines.
class SuFoldPlaceholder final : public QWidget
{
public:
    SuFoldPlaceholder(SuPlainTextEdit* editor, int blockNumber);

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    bool event(QEvent* event) override;

private:
    SuPlainTextEdit* mEditor { nullptr };
    int mBlock { -1 };
};

// QPlainTextEdit keeps the block/scroll geometry helpers protected, so the viewer reads the
// scroll position through a small subclass instead of guessing at scrollbar values. The same
// subclass owns the optional line-number gutter.
class SuPlainTextEdit final : public QPlainTextEdit
{
public:
    explicit SuPlainTextEdit(SuPlainTextViewer* viewer, QWidget* parent = nullptr);

    SuViewerState viewState() const;
    void restoreViewState(const SuViewerState& state);
    QPair<int, int> visibleBlockRange() const;

    void setCursorStyle(SuTextViewer::SuCursorStyle style);
    SuTextViewer::SuCursorStyle cursorStyle() const;
    QRect cursorCellRect() const;

    int lineNumberAreaWidth() const;
    void setLineNumbersVisible(bool visible);
    bool lineNumbersVisible() const;
    void lineNumberAreaPaintEvent(QPaintEvent* event);
    void setLineNumberLabelProvider(std::function<QString(int)> provider);
    QString lineNumberLabel(int blockNumber) const;
    void setLineNumberWidthHint(int characters);
    void refreshGutter();

    using FoldPreviewHighlighter = std::function<SuTextHighlightSpans(const QString& text)>;

    void setEditorTheme(const SuEditorTheme& theme);
    void setFoldMarkers(const QHash<int, SuFoldMarker>& markers);
    void setFoldPreviewHighlighter(FoldPreviewHighlighter highlighter);
    void refreshFoldPreviewLayout();
    QString foldPreview(int blockNumber);
    void setFoldClickHandler(std::function<void(int)> handler);
    void requestFoldToggle(int blockNumber);
    void foldMarkerClickedAt(const QPoint& position);

    void setInlineAnnotations(const QString& owner, const QHash<int, SuInlineAnnotation>& annotations);
    void clearInlineAnnotations(const QString& owner);
    QHash<int, SuInlineAnnotation> inlineAnnotations(const QString& owner) const;
    void setGutterMarks(const QString& owner, const QList<SuGutterMark>& marks);
    QList<SuGutterMark> gutterMarks(const QString& owner) const;
    void clearGutterMarks(const QString& owner);
    void setLineChangeBars(const QString& owner, const QList<SuLineChangeBar>& bars);
    QList<SuLineChangeBar> lineChangeBars(const QString& owner) const;
    void clearLineChangeBars(const QString& owner);
    void setDiagnosticsColumnVisible(bool visible);
    bool diagnosticsColumnVisible() const;
    void setGutterClickHandler(std::function<void(int)> handler);
    void gutterMarkClickedAt(const QPoint& position);
    QString gutterToolTipAt(const QPoint& position) const;

protected:
    void resizeEvent(QResizeEvent* event) override;
    void changeEvent(QEvent* event) override;
    void contextMenuEvent(QContextMenuEvent* event) override;
    void paintEvent(QPaintEvent* event) override;
    void focusInEvent(QFocusEvent* event) override;
    void focusOutEvent(QFocusEvent* event) override;

private:
    bool gutterVisible() const;
    int foldColumnWidth() const;
    int diagnosticsColumnWidth() const;
    int annotationColumnWidth() const;
    void updateAnnotationColumnWidth();
    int blockAtY(int y) const;
    void rebuildGutterIndex();
    void rebuildInlineAnnotationIndex();
    void rebuildLineChangeIndex();
    void updateGutterVisibility();
    void updateLineNumberAreaWidth();
    void updateLineNumberArea(const QRect& rect, int dy);
    void updateFoldPlaceholders();
    QString foldedPreview(const SuFoldMarker& marker);
    int foldPreviewLineBudget() const;
    int foldPreviewTabSize() const;

    SuPlainTextViewer* mViewer { nullptr };
    std::function<QString(int)> mLineNumberLabelProvider;
    int mLineNumberWidthHint { 0 };
    SuLineNumberArea* mLineNumberArea { nullptr };
    QHash<int, SuFoldMarker> mFoldMarkers;
    QHash<int, SuFoldPlaceholder*> mFoldPlaceholders;
    struct FoldPreviewCacheEntry
    {
        int endBlock { -1 };
        bool keepLastLine { true };
        int maxLines { 0 };
        int tabSize { 0 };
        QString html;
    };
    QHash<int, FoldPreviewCacheEntry> mFoldPreviewCache;
    FoldPreviewHighlighter mFoldPreviewHighlighter;
    SuEditorTheme mEditorTheme;
    bool mHasEditorTheme { false };
    QMap<QString, QHash<int, SuInlineAnnotation>> mInlineAnnotations;
    QHash<int, SuInlineAnnotation> mInlineAnnotationIndex;
    QMap<QString, QList<SuGutterMark>> mGutterMarks;
    QHash<int, SuGutterMark> mGutterIndex;
    QMap<QString, QList<SuLineChangeBar>> mLineChangeBars;
    QHash<int, SuLineChangeBar> mLineChangeIndex;
    std::function<void(int)> mFoldClickHandler;
    std::function<void(int)> mGutterClickHandler;
    int mAnnotationColumnWidth { 0 };
    bool mLineNumbersVisible { false };
    bool mDiagnosticsColumnVisible { false };
    SuTextViewer::SuCursorStyle mCursorStyle { SuTextViewer::SuCursorStyle::Line };
    int mNativeCursorWidth { 1 };
};

SuFoldPlaceholder::SuFoldPlaceholder(SuPlainTextEdit* editor, int blockNumber) :
    QWidget { editor->viewport() }, mEditor { editor }, mBlock { blockNumber }
{
    setObjectName(QStringLiteral("suFoldPlaceholder"));
    setCursor(Qt::PointingHandCursor);
    setFocusPolicy(Qt::NoFocus);
}

void SuFoldPlaceholder::paintEvent(QPaintEvent* event)
{
    Q_UNUSED(event)

    QPainter painter { this };
    painter.setRenderHint(QPainter::Antialiasing, true);

    QColor background = palette().color(QPalette::Button);
    background.setAlpha(235);
    const QRectF box = QRectF { rect() }.adjusted(0.5, 0.5, -0.5, -0.5);
    painter.setPen(palette().color(QPalette::Mid));
    painter.setBrush(background);
    painter.drawRoundedRect(box, 3, 3);

    painter.setPen(palette().color(QPalette::PlaceholderText));
    painter.drawText(rect(), Qt::AlignCenter, QStringLiteral("..."));
}

void SuFoldPlaceholder::mousePressEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton)
    {
        mEditor->requestFoldToggle(mBlock);
        event->accept();
        return;
    }
    QWidget::mousePressEvent(event);
}

bool SuFoldPlaceholder::event(QEvent* event)
{
    if (event->type() != QEvent::ToolTip)
    {
        return QWidget::event(event);
    }

    // Build the rich preview only when the user actually hovers: it runs the language
    // highlighter over the hidden text, which must not happen on every edit or scroll.
    auto* help = static_cast<QHelpEvent*>(event);
    const QString html = mEditor->foldPreview(mBlock);
    if (html.isEmpty())
    {
        return false;
    }
    QToolTip::showText(help->globalPos(), html, this);
    return true;
}

class SuLineNumberArea final : public QWidget
{
public:
    explicit SuLineNumberArea(SuPlainTextEdit* editor) :
        QWidget { editor }, mEditor { editor }
    {
        setObjectName(QStringLiteral("suLineNumberArea"));
    }

    QSize sizeHint() const override
    {
        return { mEditor->lineNumberAreaWidth(), 0 };
    }

protected:
    void paintEvent(QPaintEvent* event) override
    {
        mEditor->lineNumberAreaPaintEvent(event);
    }

    void mousePressEvent(QMouseEvent* event) override
    {
        // The gutter is a toggle surface: place/remove a breakpoint or a fold only on the
        // primary button, so a context-menu or middle click cannot silently change the state.
        if (event->button() == Qt::LeftButton)
        {
            mEditor->gutterMarkClickedAt(event->position().toPoint());
            return;
        }
        QWidget::mousePressEvent(event);
    }

    bool event(QEvent* event) override
    {
        if (event->type() == QEvent::ToolTip)
        {
            auto* help = static_cast<QHelpEvent*>(event);
            const QString tip = mEditor->gutterToolTipAt(help->pos());
            if (!tip.isEmpty())
            {
                QToolTip::showText(help->globalPos(), tip, this);
                return true;
            }
            return false;
        }
        return QWidget::event(event);
    }

private:
    SuPlainTextEdit* mEditor { nullptr };
};

SuPlainTextEdit::SuPlainTextEdit(SuPlainTextViewer* viewer, QWidget* parent) :
    QPlainTextEdit { parent }, mViewer { viewer }
{
    mLineNumberArea = new SuLineNumberArea { this };
    mLineNumberArea->hide();

    connect(this, &QPlainTextEdit::blockCountChanged, this, [this](int)
    {
        updateLineNumberAreaWidth();
    });
    connect(this, &QPlainTextEdit::updateRequest, this, [this](const QRect& rect, int dy)
    {
        updateLineNumberArea(rect, dy);
    });
    connect(this, &QPlainTextEdit::cursorPositionChanged, this, [this]()
    {
        if (gutterVisible())
        {
            mLineNumberArea->update();
        }
        if (mCursorStyle == SuTextViewer::SuCursorStyle::Block)
        {
            viewport()->update();
        }
    });
    // A preview is built from the current blocks; any edit invalidates its HTML.
    connect(this, &QPlainTextEdit::textChanged, this, [this]()
    {
        mFoldPreviewCache.clear();
    });
}

SuViewerState SuPlainTextEdit::viewState() const
{
    SuViewerState state;
    const QTextBlock block = firstVisibleBlock();
    if (block.isValid())
    {
        state.firstBlock = block.blockNumber();
        state.blockOffset = qRound(blockBoundingGeometry(block).translated(contentOffset()).top());
    }

    state.horizontalOffset = horizontalScrollBar()->value();
    return state;
}

void SuPlainTextEdit::restoreViewState(const SuViewerState& state)
{
    if (state.firstBlock >= 0)
    {
        const QTextBlock block = document()->findBlockByNumber(state.firstBlock);
        if (block.isValid())
        {
            // QPlainTextEdit's vertical scrollbar counts *lines*, not blocks and not pixels: a
            // wrapped block occupies several of them. The block's first line is therefore the
            // value that puts that block back on the first line of the viewport in both wrap
            // modes (without wrap a block is one line). The previous code added the block's pixel
            // offset to that line number, which clamped to the last line and sent the view to the
            // end of the file whenever the text had been replaced.
            verticalScrollBar()->setValue(block.firstLineNumber());
        }
    }

    horizontalScrollBar()->setValue(state.horizontalOffset);
}

QPair<int, int> SuPlainTextEdit::visibleBlockRange() const
{
    const QTextBlock first = firstVisibleBlock();
    if (!first.isValid() || !viewport() || viewport()->height() <= 0)
    {
        return { -1, -1 };
    }

    const QTextCursor lastCursor = cursorForPosition(QPoint(0, viewport()->height() - 1));
    const QTextBlock last = lastCursor.block().isValid() ? lastCursor.block() : first;
    return { first.blockNumber(), qMax(first.blockNumber(), last.blockNumber()) };
}

void SuPlainTextEdit::setCursorStyle(SuTextViewer::SuCursorStyle style)
{
    if (mCursorStyle == style)
    {
        return;
    }

    if (style == SuTextViewer::SuCursorStyle::Block)
    {
        // The native caret is a line; drawing the block over it would leave a one-pixel seam.
        mNativeCursorWidth = qMax(1, cursorWidth());
        setCursorWidth(0);
    }
    else
    {
        setCursorWidth(qMax(1, mNativeCursorWidth));
    }
    mCursorStyle = style;
    viewport()->update();
}

SuTextViewer::SuCursorStyle SuPlainTextEdit::cursorStyle() const
{
    return mCursorStyle;
}

QRect SuPlainTextEdit::cursorCellRect() const
{
    const QTextCursor cursor = textCursor();
    const QRect caret = cursorRect(cursor);
    // A zero-width caret is still a usable position: the block mode sets cursorWidth(0), and
    // that makes QRect::isValid() false even though left/top/height are meaningful.
    if (caret.height() <= 0)
    {
        return {};
    }

    // The next character's caret marks the far edge of this cell. A tab or a wide CJK glyph
    // therefore gets its real width; at the end of a line (where the next caret is on another
    // line) fall back to one space.
    QTextCursor next = cursor;
    next.movePosition(QTextCursor::NextCharacter);
    const QRect nextCaret = cursorRect(next);

    int left = caret.left();
    int width = 0;
    if (nextCaret.height() > 0 && nextCaret.top() == caret.top())
    {
        left = qMin(caret.left(), nextCaret.left());
        width = qAbs(nextCaret.left() - caret.left());
    }
    if (width <= 0)
    {
        // The caret is on the last character of a line (or a wrapped segment), so the next
        // caret is already on another line. Use the character itself; a tab expands to the
        // next tab stop relative to the block start.
        const QTextBlock block = cursor.block();
        const int column = cursor.positionInBlock();
        const QString text = block.text();
        if (column < text.size())
        {
            const QChar character = text.at(column);
            if (character == QLatin1Char { '\t' })
            {
                const int tab = qMax(1, qRound(tabStopDistance()));
                const QRect blockStart = cursorRect(QTextCursor { block });
                const int offset = qMax(0, caret.left() - blockStart.left());
                width = tab - (offset % tab);
            }
            else
            {
                int length = 1;
                if (character.isHighSurrogate() && column + 1 < text.size() && text.at(column + 1).isLowSurrogate())
                {
                    length = 2;
                }
                width = fontMetrics().horizontalAdvance(text.mid(column, length));
            }
        }
    }
    if (width <= 0)
    {
        width = fontMetrics().horizontalAdvance(QLatin1Char { ' ' });
    }
    if (width <= 0)
    {
        width = 1;
    }

    const int height = caret.height() > 0 ? caret.height() : fontMetrics().height();
    return { left, caret.top(), width, height };
}

int SuPlainTextEdit::lineNumberAreaWidth() const
{
    if (!gutterVisible())
    {
        return 0;
    }

    // Left to right: annotation column, severity column, line numbers, fold column.
    int width = annotationColumnWidth() + diagnosticsColumnWidth();
    if (mLineNumbersVisible)
    {
        const int digits = qMax(mLineNumberWidthHint, QString::number(qMax(1, blockCount())).size());
        width += 12 + fontMetrics().horizontalAdvance(QLatin1Char { '9' }) * digits;
    }
    width += foldColumnWidth();
    return width;
}

void SuPlainTextEdit::setLineChangeBars(const QString& owner, const QList<SuLineChangeBar>& bars)
{
    if (owner.isEmpty())
    {
        return;
    }
    if (bars.isEmpty())
    {
        clearLineChangeBars(owner);
        return;
    }
    mLineChangeBars.insert(owner, bars);
    rebuildLineChangeIndex();
    if (mLineNumberArea)
    {
        mLineNumberArea->update();
    }
}

QList<SuLineChangeBar> SuPlainTextEdit::lineChangeBars(const QString& owner) const
{
    return mLineChangeBars.value(owner);
}

void SuPlainTextEdit::clearLineChangeBars(const QString& owner)
{
    if (mLineChangeBars.remove(owner) <= 0)
    {
        return;
    }
    rebuildLineChangeIndex();
    if (mLineNumberArea)
    {
        mLineNumberArea->update();
    }
}

void SuPlainTextEdit::rebuildLineChangeIndex()
{
    mLineChangeIndex.clear();
    for (auto owner = mLineChangeBars.cbegin(); owner != mLineChangeBars.cend(); ++owner)
    {
        for (const SuLineChangeBar& bar : owner.value())
        {
            if (bar.block >= 0)
            {
                // A drawn bar beats a deletion caret at the same block.
                const auto existing = mLineChangeIndex.constFind(bar.block);
                if (existing == mLineChangeIndex.constEnd() || existing->deletion || !bar.deletion)
                {
                    mLineChangeIndex.insert(bar.block, bar);
                }
            }
        }
    }
}

void SuPlainTextEdit::setLineNumbersVisible(bool visible)
{
    if (mLineNumbersVisible == visible)
    {
        return;
    }

    mLineNumbersVisible = visible;
    updateGutterVisibility();
    updateLineNumberAreaWidth();
    mLineNumberArea->update();
}

bool SuPlainTextEdit::lineNumbersVisible() const
{
    return mLineNumbersVisible;
}

bool SuPlainTextEdit::gutterVisible() const
{
    return mLineNumbersVisible || !mFoldMarkers.isEmpty() || mDiagnosticsColumnVisible ||
           !mInlineAnnotationIndex.isEmpty();
}

int SuPlainTextEdit::annotationColumnWidth() const
{
    return mAnnotationColumnWidth;
}

void SuPlainTextEdit::updateAnnotationColumnWidth()
{
    if (mInlineAnnotationIndex.isEmpty())
    {
        mAnnotationColumnWidth = 0;
        return;
    }
    int width = 0;
    for (auto annotation = mInlineAnnotationIndex.cbegin(); annotation != mInlineAnnotationIndex.cend(); ++annotation)
    {
        width = qMax(width, fontMetrics().horizontalAdvance(annotation.value().text));
    }
    mAnnotationColumnWidth = qBound(MinInlineAnnotationColumnWidth, width + 16, MaxInlineAnnotationColumnWidth);
}

void SuPlainTextEdit::setInlineAnnotations(const QString& owner, const QHash<int, SuInlineAnnotation>& annotations)
{
    if (owner.isEmpty())
    {
        return;
    }
    if (annotations.isEmpty())
    {
        clearInlineAnnotations(owner);
        return;
    }
    mInlineAnnotations.insert(owner, annotations);
    rebuildInlineAnnotationIndex();
    updateAnnotationColumnWidth();
    updateGutterVisibility();
    updateLineNumberAreaWidth();
    mLineNumberArea->raise();
    mLineNumberArea->update();
}

void SuPlainTextEdit::clearInlineAnnotations(const QString& owner)
{
    if (mInlineAnnotations.remove(owner) <= 0)
    {
        return;
    }
    rebuildInlineAnnotationIndex();
    updateAnnotationColumnWidth();
    updateGutterVisibility();
    updateLineNumberAreaWidth();
    mLineNumberArea->update();
}

QHash<int, SuInlineAnnotation> SuPlainTextEdit::inlineAnnotations(const QString& owner) const
{
    return mInlineAnnotations.value(owner);
}

void SuPlainTextEdit::rebuildInlineAnnotationIndex()
{
    mInlineAnnotationIndex.clear();
    for (auto owner = mInlineAnnotations.cbegin(); owner != mInlineAnnotations.cend(); ++owner)
    {
        for (auto annotation = owner.value().cbegin(); annotation != owner.value().cend(); ++annotation)
        {
            mInlineAnnotationIndex.insert(annotation.key(), annotation.value());
        }
    }
}

int SuPlainTextEdit::diagnosticsColumnWidth() const
{
    return mDiagnosticsColumnVisible ? DiagnosticsColumnWidth : 0;
}

int SuPlainTextEdit::foldColumnWidth() const
{
    return mFoldMarkers.isEmpty() ? 0 : 18;
}

void SuPlainTextEdit::setDiagnosticsColumnVisible(bool visible)
{
    if (mDiagnosticsColumnVisible == visible)
    {
        return;
    }

    mDiagnosticsColumnVisible = visible;
    updateGutterVisibility();
    updateLineNumberAreaWidth();
    mLineNumberArea->raise();
    mLineNumberArea->update();
}

bool SuPlainTextEdit::diagnosticsColumnVisible() const
{
    return mDiagnosticsColumnVisible;
}

void SuPlainTextEdit::updateGutterVisibility()
{
    mLineNumberArea->setVisible(gutterVisible());
}

void SuPlainTextEdit::setFoldMarkers(const QHash<int, SuFoldMarker>& markers)
{
    if (mFoldMarkers == markers)
    {
        updateFoldPlaceholders();
        return;
    }

    mFoldMarkers = markers;
    mFoldPreviewCache.clear();
    updateGutterVisibility();
    updateLineNumberAreaWidth();
    mLineNumberArea->update();
    updateFoldPlaceholders();
}

void SuPlainTextEdit::setFoldClickHandler(std::function<void(int)> handler)
{
    mFoldClickHandler = std::move(handler);
}

void SuPlainTextEdit::setGutterMarks(const QString& owner, const QList<SuGutterMark>& marks)
{
    if (marks.isEmpty())
    {
        clearGutterMarks(owner);
        return;
    }

    mGutterMarks.insert(owner, marks);
    rebuildGutterIndex();
    updateGutterVisibility();
    updateLineNumberAreaWidth();
    mLineNumberArea->raise();
    mLineNumberArea->update();
}

QList<SuGutterMark> SuPlainTextEdit::gutterMarks(const QString& owner) const
{
    return mGutterMarks.value(owner);
}

void SuPlainTextEdit::clearGutterMarks(const QString& owner)
{
    if (mGutterMarks.remove(owner) <= 0)
    {
        return;
    }

    rebuildGutterIndex();
    updateGutterVisibility();
    updateLineNumberAreaWidth();
    mLineNumberArea->update();
}

void SuPlainTextEdit::rebuildGutterIndex()
{
    mGutterIndex.clear();
    for (auto owner = mGutterMarks.cbegin(); owner != mGutterMarks.cend(); ++owner)
    {
        for (const SuGutterMark& mark : owner.value())
        {
            // One mark per block: a later owner wins, and the projection only ever has one.
            mGutterIndex.insert(mark.block, mark);
        }
    }
}

void SuPlainTextEdit::setGutterClickHandler(std::function<void(int)> handler)
{
    mGutterClickHandler = std::move(handler);
}

int SuPlainTextEdit::blockAtY(int y) const
{
    QTextBlock block = firstVisibleBlock();
    int top = qRound(blockBoundingGeometry(block).translated(contentOffset()).top());
    int bottom = top + qRound(blockBoundingRect(block).height());
    while (block.isValid() && top <= y)
    {
        if (block.isVisible() && y < bottom)
        {
            return block.blockNumber();
        }
        block = block.next();
        top = bottom;
        bottom = top + qRound(blockBoundingRect(block).height());
    }
    return -1;
}

void SuPlainTextEdit::gutterMarkClickedAt(const QPoint& position)
{
    const int annotationsWidth = annotationColumnWidth();
    const int diagnosticsWidth = diagnosticsColumnWidth();
    if (diagnosticsWidth <= 0 || position.x() < annotationsWidth || position.x() >= annotationsWidth + diagnosticsWidth)
    {
        foldMarkerClickedAt(position);
        return;
    }

    const int blockNumber = blockAtY(position.y());
    if (blockNumber >= 0 && mGutterClickHandler)
    {
        // The owner decides what a line without a mark means: diagnostics ignore it, the
        // breakpoint handler toggles a breakpoint there.
        mGutterClickHandler(blockNumber);
    }
}

QString SuPlainTextEdit::gutterToolTipAt(const QPoint& position) const
{
    const int annotationsWidth = annotationColumnWidth();
    if (annotationsWidth > 0 && position.x() >= 0 && position.x() < annotationsWidth)
    {
        const int blockNumber = blockAtY(position.y());
        return blockNumber >= 0 ? mInlineAnnotationIndex.value(blockNumber).toolTip : QString {};
    }

    const int diagnosticsWidth = diagnosticsColumnWidth();
    if (diagnosticsWidth <= 0 || position.x() < annotationsWidth || position.x() >= annotationsWidth + diagnosticsWidth)
    {
        return {};
    }

    const int blockNumber = blockAtY(position.y());
    if (blockNumber < 0)
    {
        return {};
    }
    return mGutterIndex.value(blockNumber).toolTip;
}

void SuPlainTextEdit::setEditorTheme(const SuEditorTheme& theme)
{
    mEditorTheme = theme;
    mHasEditorTheme = true;
    // The fold preview HTML bakes the theme colors, so a switch must rebuild it.
    mFoldPreviewCache.clear();
    updateFoldPlaceholders();
}

void SuPlainTextEdit::setFoldPreviewHighlighter(FoldPreviewHighlighter highlighter)
{
    mFoldPreviewHighlighter = std::move(highlighter);
    mFoldPreviewCache.clear();
    updateFoldPlaceholders();
}

void SuPlainTextEdit::refreshFoldPreviewLayout()
{
    // The tooltip HTML bakes the editor font and the placeholder geometry follows the line
    // height, so a font switch invalidates both.
    mFoldPreviewCache.clear();
    updateFoldPlaceholders();
}

QString SuPlainTextEdit::foldPreview(int blockNumber)
{
    const auto marker = mFoldMarkers.constFind(blockNumber);
    if (marker == mFoldMarkers.cend())
    {
        return {};
    }
    return foldedPreview(marker.value());
}

void SuPlainTextEdit::requestFoldToggle(int blockNumber)
{
    if (mFoldClickHandler)
    {
        mFoldClickHandler(blockNumber);
    }
}

int SuPlainTextEdit::foldPreviewLineBudget() const
{
    // A tooltip has no scrollbar, so the preview is bounded by the screen instead of a fixed
    // line count: show as much of the folded code as a comfortable box can hold. The tooltip
    // asks for the editor font (foldPreviewBaseStyle()), but budget for the taller of it and
    // the application font so a substituted tooltip font cannot overflow the box.
    const QScreen* currentScreen = screen();
    const QRect available = currentScreen ? currentScreen->availableGeometry() : QRect { 0, 0, 1280, 800 };
    const int heightBudget = qBound(120, available.height() * 7 / 10, 760);
    const int tooltipFontHeight = QFontMetrics { QGuiApplication::font() }.height();
    const int lineHeight = qMax(1, qMax(fontMetrics().height(), tooltipFontHeight));
    return qMax(1, (heightBudget - 24) / lineHeight);
}

int SuPlainTextEdit::foldPreviewTabSize() const
{
    const QFontMetricsF metrics { font() };
    const qreal space = metrics.horizontalAdvance(QLatin1Char { ' ' });
    if (space <= 0.0)
    {
        return 4;
    }
    return qBound(1, qRound(tabStopDistance() / space), 32);
}

QString SuPlainTextEdit::foldedPreview(const SuFoldMarker& marker)
{
    // A braced range keeps its closing line visible; a comment paragraph or an YAML
    // indentation block hides through the last block. The preview must end at the last hidden
    // line, or a three-line fold shows only its first two lines.
    const int hiddenEndBlock = marker.keepLastLine ? marker.endBlock - 1 : marker.endBlock;
    if (!document() || hiddenEndBlock <= marker.block)
    {
        return {};
    }

    const int maxLines = foldPreviewLineBudget();
    const int tabSize = foldPreviewTabSize();
    const auto cached = mFoldPreviewCache.constFind(marker.block);
    if (cached != mFoldPreviewCache.cend() && cached->endBlock == marker.endBlock &&
        cached->keepLastLine == marker.keepLastLine && cached->maxLines == maxLines &&
        cached->tabSize == tabSize)
    {
        return cached->html;
    }

    constexpr int MaxLineLength = 160;

    struct PreviewLine
    {
        int block { -1 };
        int visibleLength { 0 };
        QString text;
    };

    QList<PreviewLine> lines;
    const int last = qMin(hiddenEndBlock + 1, marker.block + 1 + maxLines);
    for (int number = marker.block + 1; number < last; ++number)
    {
        const QTextBlock block = document()->findBlockByNumber(number);
        if (!block.isValid())
        {
            break;
        }

        // Keep the leading indentation; only the invisible trailing padding is dropped.
        QString text = expandFoldPreviewTabs(block.text(), tabSize);
        int visible = text.size();
        while (visible > 0 && text.at(visible - 1) == QLatin1Char { ' ' })
        {
            --visible;
        }
        text.truncate(visible);

        PreviewLine line;
        line.block = number;
        line.visibleLength = visible;
        if (text.size() > MaxLineLength)
        {
            text = text.left(MaxLineLength) + QChar { 0x2026 };
            line.visibleLength = MaxLineLength;
        }
        line.text = text;
        lines.append(line);
    }

    QString html;
    if (!lines.isEmpty())
    {
        QStringList htmlLines;
        if (mFoldPreviewHighlighter)
        {
            // The preview shows only the top of the folded range; context above and below it
            // keeps tree-sitter and the lexical block state from starting or ending inside a
            // construct. The trailing context matters for a folded block comment: the hidden
            // lines end before `*/`, and a slice cut there parses the comment body as code.
            // Tabs are expanded in the slice too, so a span maps directly to a display column.
            constexpr int ContextLines = 20;
            const int contextStart = qMax(0, marker.block - ContextLines);
            const int shownEnd = lines.last().block;
            const int contextEnd = qMin(document()->blockCount() - 1, shownEnd + ContextLines);
            QStringList sliceLines;
            QHash<int, int> blockOffsets;
            int offset = 0;
            for (int number = contextStart; number <= contextEnd; ++number)
            {
                const QTextBlock block = document()->findBlockByNumber(number);
                const QString text = block.isValid() ? expandFoldPreviewTabs(block.text(), tabSize) : QString {};
                blockOffsets.insert(number, offset);
                sliceLines.append(text);
                offset += text.size() + 1;
            }

            const SuTextHighlightSpans spans = mFoldPreviewHighlighter(sliceLines.join(QLatin1Char { '\n' }));
            const SuEditorTheme theme = mHasEditorTheme ? mEditorTheme : SuEditorTheme::fromPalette(palette());
            for (const PreviewLine& line : lines)
            {
                QList<int> roles;
                roles.fill(-1, line.visibleLength);
                const int blockOffset = blockOffsets.value(line.block, -1);
                if (blockOffset >= 0 && line.visibleLength > 0)
                {
                    const int lineEnd = blockOffset + line.visibleLength;
                    for (const SuTextHighlightSpan& span : spans)
                    {
                        const int spanStart = qMax(span.start, blockOffset);
                        const int spanEnd = qMin(span.start + span.length, lineEnd);
                        for (int position = spanStart; position < spanEnd; ++position)
                        {
                            roles[position - blockOffset] = static_cast<int>(span.role);
                        }
                    }
                }
                htmlLines.append(foldPreviewLineHtml(line.text, roles, theme));
            }
        }
        else
        {
            for (const PreviewLine& line : lines)
            {
                htmlLines.append(line.text.toHtmlEscaped());
            }
        }

        if (hiddenEndBlock >= last)
        {
            htmlLines.append(QString { QChar { 0x2026 } });
        }
        html = QStringLiteral("<pre style=\"%1\">%2</pre>")
                   .arg(foldPreviewBaseStyle(font()), htmlLines.join(QLatin1Char { '\n' }));
    }

    mFoldPreviewCache.insert(marker.block,
                             FoldPreviewCacheEntry { marker.endBlock, marker.keepLastLine, maxLines, tabSize, html });
    return html;
}

void SuPlainTextEdit::updateFoldPlaceholders()
{
    if (!document())
    {
        return;
    }

    // Only the visible blocks can own a placeholder. The visible range bounds the marker scan,
    // so a 400k-line file with one top-level fold does not walk every block on each scroll
    // (hidden blocks still have to be skipped explicitly: the range spans them by number).
    const QRect viewportRect = viewport()->rect();
    const QPair<int, int> visibleRange = visibleBlockRange();
    QSet<int> wanted;
    if (visibleRange.first >= 0)
    {
        for (auto it = mFoldMarkers.cbegin(); it != mFoldMarkers.cend(); ++it)
        {
            const SuFoldMarker& marker = it.value();
            if (!marker.collapsed || marker.start < 0 || marker.block < visibleRange.first ||
                marker.block > visibleRange.second)
            {
                continue;
            }
            const QTextBlock block = document()->findBlockByNumber(marker.block);
            if (!block.isValid() || !block.isVisible() || marker.start < block.position() ||
                marker.start >= block.position() + block.length())
            {
                continue;
            }
            wanted.insert(marker.block);
        }
    }

    for (auto it = mFoldPlaceholders.begin(); it != mFoldPlaceholders.end();)
    {
        if (!wanted.contains(it.key()))
        {
            it.value()->hide();
            it.value()->deleteLater();
            it = mFoldPlaceholders.erase(it);
        }
        else
        {
            ++it;
        }
    }

    for (int blockNumber : wanted)
    {
        const SuFoldMarker marker = mFoldMarkers.value(blockNumber);
        const QTextBlock block = document()->findBlockByNumber(blockNumber);
        if (!block.isValid())
        {
            continue;
        }
        // The box always follows the first line's text with the trailing padding removed. A
        // brace on that line, when it is a real block opener, is the last non-space character,
        // so this also places the box right after it. Searching for an arbitrary `{` instead
        // lands inside constructs such as shell `${variable}` and splits the line's wording.
        const QString text = block.text();
        int anchor = text.size();
        while (anchor > 0 && text.at(anchor - 1).isSpace())
        {
            --anchor;
        }
        QTextCursor cursor { document() };
        cursor.setPosition(block.position() + anchor);
        const QRect caret = cursorRect(cursor);
        if (!caret.isValid() || caret.bottom() < viewportRect.top() || caret.top() > viewportRect.bottom())
        {
            continue;
        }

        SuFoldPlaceholder*& placeholder = mFoldPlaceholders[blockNumber];
        if (!placeholder)
        {
            placeholder = new SuFoldPlaceholder { this, blockNumber };
        }
        placeholder->setFont(font());

        // One text line tall, with horizontal breathing room around the dots.
        const int width = fontMetrics().horizontalAdvance(QStringLiteral("...")) + 16;
        const int height = qMax(1, caret.height());
        placeholder->setFixedSize(width, height);

        const int x = qBound(0, caret.left() + 2, qMax(0, viewportRect.width() - width));
        placeholder->move(x, caret.top());
        placeholder->show();
        placeholder->raise();
    }
}

void SuPlainTextEdit::foldMarkerClickedAt(const QPoint& position)
{
    const int foldWidth = foldColumnWidth();
    if (foldWidth <= 0)
    {
        return;
    }

    // The fold column is the rightmost part of the gutter, after the severity and number columns.
    const int foldStart = mLineNumberArea->width() - foldWidth;
    if (position.x() < foldStart || position.x() >= foldStart + foldWidth)
    {
        return;
    }

    const int blockNumber = blockAtY(position.y());
    if (blockNumber < 0 || !mFoldMarkers.contains(blockNumber))
    {
        return;
    }
    if (mFoldClickHandler)
    {
        mFoldClickHandler(blockNumber);
    }
}

void SuPlainTextEdit::setLineNumberLabelProvider(std::function<QString(int)> provider)
{
    mLineNumberLabelProvider = std::move(provider);
    updateLineNumberAreaWidth();
    if (mLineNumberArea)
    {
        mLineNumberArea->update();
    }
}

QString SuPlainTextEdit::lineNumberLabel(int blockNumber) const
{
    return mLineNumberLabelProvider ? mLineNumberLabelProvider(blockNumber) : QString::number(blockNumber + 1);
}

void SuPlainTextEdit::setLineNumberWidthHint(int characters)
{
    const int hint = qMax(0, characters);
    if (mLineNumberWidthHint == hint)
    {
        return;
    }
    mLineNumberWidthHint = hint;
    updateLineNumberAreaWidth();
    if (mLineNumberArea)
    {
        mLineNumberArea->update();
    }
}

void SuPlainTextEdit::lineNumberAreaPaintEvent(QPaintEvent* event)
{
    QPainter painter { mLineNumberArea };
    // The gutter keeps the theme's gutterBackground; the current-line tint belongs to the text
    // row, not to the whole rail.
    painter.fillRect(event->rect(), palette().color(QPalette::Window));
    painter.setFont(font());
    painter.setRenderHint(QPainter::Antialiasing, true);

    const int annotationsWidth = annotationColumnWidth();
    const int diagnosticsWidth = diagnosticsColumnWidth();
    const int foldWidth = foldColumnWidth();
    const int numbersWidth = qMax(0, mLineNumberArea->width() - foldWidth - diagnosticsWidth - annotationsWidth);
    QTextBlock block = firstVisibleBlock();
    int blockNumber = block.blockNumber();
    int top = qRound(blockBoundingGeometry(block).translated(contentOffset()).top());
    int bottom = top + qRound(blockBoundingRect(block).height());
    const int currentBlock = textCursor().blockNumber();

    while (block.isValid() && top <= event->rect().bottom())
    {
        if (block.isVisible() && bottom >= event->rect().top())
        {
            if (annotationsWidth > 0)
            {
                const auto annotation = mInlineAnnotationIndex.constFind(blockNumber);
                if (annotation != mInlineAnnotationIndex.constEnd() && !annotation->text.isEmpty())
                {
                    const int lineHeight = qRound(blockBoundingRect(block).height());
                    painter.setPen(palette().color(QPalette::PlaceholderText));
                    const QString text =
                        fontMetrics().elidedText(annotation->text, Qt::ElideRight, qMax(0, annotationsWidth - 8));
                    painter.drawText(QRect { 4, top, qMax(0, annotationsWidth - 8), lineHeight },
                                     Qt::AlignLeft | Qt::AlignVCenter, text);
                }
            }

            if (mLineNumbersVisible)
            {
                const QString label = lineNumberLabel(blockNumber);
                if (!label.isEmpty())
                {
                    painter.setPen(
                        palette().color(blockNumber == currentBlock ? QPalette::Text : QPalette::PlaceholderText));
                    painter.drawText(annotationsWidth + diagnosticsWidth, top, qMax(0, numbersWidth - 6),
                                     fontMetrics().height(), Qt::AlignRight, label);
                }

                // A logical line with more than one visual line shows a wrap glyph on each
                // continuation row of the number column. The block's line number stays on the
                // first row, so the glyph is both the continuation marker and the empty-row
                // placeholder for wrapped text.
                const QTextLayout* layout = block.layout();
                if (mViewer && mViewer->wordWrap() && layout && layout->lineCount() > 1 && numbersWidth > 0)
                {
                    constexpr int WrapGlyphSide = 12;
                    const int side = qMin(WrapGlyphSide, qMax(1, numbersWidth - 4));
                    const int iconX = annotationsWidth + diagnosticsWidth +
                                      qMax(0, (numbersWidth - side) / 2);
                    QColor color = palette().color(QPalette::PlaceholderText);
                    color.setAlpha(qMin(color.alpha(), WrapGutterGlyphAlpha));
                    const qreal dpr = painter.device() ? painter.device()->devicePixelRatioF() : 1.0;
                    const QPixmap icon =
                        SuIcons::pixmap(SuIconNames::WordWrap, color, QSize(side, side), dpr);
                    for (int lineIndex = 1; lineIndex < layout->lineCount(); ++lineIndex)
                    {
                        const QTextLine textLine = layout->lineAt(lineIndex);
                        const int lineTop = top + qRound(textLine.y());
                        const int lineHeight = qRound(textLine.height());
                        if (lineTop > event->rect().bottom())
                        {
                            break;
                        }
                        if (lineTop + lineHeight < event->rect().top())
                        {
                            continue;
                        }
                        const int iconY = lineTop + qMax(0, (lineHeight - side) / 2);
                        painter.drawPixmap(QRect { iconX, iconY, side, side }, icon);
                    }
                }
            }

            // The severity column is leftmost, so it never moves when the fold column appears.
            if (diagnosticsWidth > 0)
            {
                const auto mark = mGutterIndex.constFind(blockNumber);
                if (mark != mGutterIndex.constEnd())
                {
                    const SuGutterMark& value = mark.value();
                    QColor color = value.color;
                    if (!color.isValid())
                    {
                        color = palette().color(QPalette::Text);
                    }

                    const int lineHeight = qRound(blockBoundingRect(block).height());
                    if (!value.icon.isEmpty())
                    {
                        if (value.hollow)
                        {
                            color.setAlpha(qMin(color.alpha(), StaleGutterMarkAlpha));
                        }
                        const qreal dpr = painter.device() ? painter.device()->devicePixelRatioF() : 1.0;
                        const int side = value.size > 0 ? value.size : GutterIconSide;
                        const QPixmap icon = SuIcons::pixmap(value.icon, color, QSize(side, side), dpr);
                        const int iconX = annotationsWidth + (diagnosticsWidth - side) / 2;
                        const int iconY = top + (lineHeight - side) / 2;
                        painter.drawPixmap(QRect { iconX, iconY, side, side }, icon);
                    }
                    else
                    {
                        const qreal radius = 3.0;
                        const QPointF center { annotationsWidth + diagnosticsWidth / 2.0, top + lineHeight / 2.0 };
                        if (value.hollow)
                        {
                            painter.setBrush(Qt::NoBrush);
                            painter.setPen(QPen { color, 1.5 });
                        }
                        else
                        {
                            painter.setPen(Qt::NoPen);
                            painter.setBrush(color);
                        }
                        painter.drawEllipse(center, radius, radius);
                    }
                }
            }

            // Change bars sit on the right edge of the number column, clear of the severity
            // and fold columns.
            const auto change = mLineChangeIndex.constFind(blockNumber);
            if (change != mLineChangeIndex.constEnd() && change->color.isValid())
            {
                const int lineHeight = qRound(blockBoundingRect(block).height());
                const int barWidth = 3;
                const int x = qMax(0, mLineNumberArea->width() - foldWidth - barWidth);
                if (change->deletion)
                {
                    // A small caret anchors the removed line at this block boundary. It is
                    // wider than the 3px bar, so right-align it with the bar's right edge
                    // instead of starting at the bar's left edge: otherwise it crosses into
                    // the fold column, or past the gutter when there is no fold column (the
                    // plain-text editor), and the right half is clipped.
                    constexpr int CaretWidth = 6;
                    const int caretX = qMax(0, mLineNumberArea->width() - foldWidth - CaretWidth);
                    QPolygon caret;
                    caret << QPoint(caretX, bottom + 1) << QPoint(caretX + CaretWidth, bottom + 1)
                          << QPoint(caretX + CaretWidth / 2, bottom + 6);
                    painter.setPen(Qt::NoPen);
                    painter.setBrush(change->color);
                    painter.drawPolygon(caret);
                }
                else
                {
                    painter.fillRect(QRect { x, top, barWidth, lineHeight }, change->color);
                }
            }

            // The fold column is to the right of the numbers, next to the text.
            if (foldWidth > 0 && mFoldMarkers.contains(blockNumber))
            {
                const bool collapsed = mFoldMarkers.value(blockNumber).collapsed;
                const int cx = annotationsWidth + diagnosticsWidth + numbersWidth + foldWidth / 2;
                const int cy = top + qRound(blockBoundingRect(block).height()) / 2;
                const int half = 4;
                QPolygon triangle;
                if (collapsed)
                {
                    triangle << QPoint(cx - half, cy - half) << QPoint(cx + half, cy) << QPoint(cx - half, cy + half);
                }
                else
                {
                    triangle << QPoint(cx - half, cy - half) << QPoint(cx + half, cy - half) << QPoint(cx, cy + half);
                }
                painter.setPen(Qt::NoPen);
                painter.setBrush(palette().color(QPalette::PlaceholderText));
                painter.drawPolygon(triangle);
            }
        }

        block = block.next();
        top = bottom;
        bottom = top + qRound(blockBoundingRect(block).height());
        ++blockNumber;
    }
}

void SuPlainTextEdit::paintEvent(QPaintEvent* event)
{
    QPlainTextEdit::paintEvent(event);

    if (mCursorStyle != SuTextViewer::SuCursorStyle::Block || !hasFocus())
    {
        return;
    }

    const QRect cell = cursorCellRect();
    if (!cell.isValid() || !viewport()->rect().intersects(cell))
    {
        return;
    }

    // Difference mode inverts whatever the cell contains, including the syntax colours and
    // the glyph itself, which is the classic Vim block without copying the character's colour.
    QPainter painter { viewport() };
    painter.setCompositionMode(QPainter::CompositionMode_Difference);
    painter.fillRect(cell, Qt::white);
}

void SuPlainTextEdit::focusInEvent(QFocusEvent* event)
{
    QPlainTextEdit::focusInEvent(event);
    if (mCursorStyle == SuTextViewer::SuCursorStyle::Block)
    {
        viewport()->update();
    }
}

void SuPlainTextEdit::focusOutEvent(QFocusEvent* event)
{
    QPlainTextEdit::focusOutEvent(event);
    if (mCursorStyle == SuTextViewer::SuCursorStyle::Block)
    {
        viewport()->update();
    }
}

void SuPlainTextEdit::contextMenuEvent(QContextMenuEvent* event)
{
    QMenu* menu = mViewer ? mViewer->createContextMenu() : nullptr;
    if (!menu)
    {
        QPlainTextEdit::contextMenuEvent(event);
        return;
    }

    menu->setAttribute(Qt::WA_DeleteOnClose);
    menu->popup(event->globalPos());
}

void SuPlainTextEdit::resizeEvent(QResizeEvent* event)
{
    QPlainTextEdit::resizeEvent(event);
    if (!mLineNumberArea)
    {
        return;
    }

    const QRect contents = contentsRect();
    mLineNumberArea->setGeometry(QRect { contents.left(), contents.top(), lineNumberAreaWidth(), contents.height() });
    updateFoldPlaceholders();
}

void SuPlainTextEdit::changeEvent(QEvent* event)
{
    QPlainTextEdit::changeEvent(event);

    switch (event->type())
    {
    case QEvent::PaletteChange:
    case QEvent::ApplicationPaletteChange:
    case QEvent::StyleChange:
    case QEvent::FontChange:
        // A theme switch repolishes the widget: re-reserve the gutter and repaint it so the
        // severity column cannot end up zero-width or covered by the viewport.
        updateAnnotationColumnWidth();
        updateGutterVisibility();
        updateLineNumberAreaWidth();
        if (mLineNumberArea)
        {
            mLineNumberArea->raise();
            mLineNumberArea->update();
        }
        // Tooltip colours come from the palette; rebuild them on the next placeholder pass.
        mFoldPreviewCache.clear();
        updateFoldPlaceholders();
        break;
    default:
        break;
    }
}

void SuPlainTextEdit::updateLineNumberAreaWidth()
{
    const int width = lineNumberAreaWidth();
    setViewportMargins(width, 0, 0, 0);
    if (mLineNumberArea)
    {
        const QRect contents = contentsRect();
        mLineNumberArea->setGeometry(QRect { contents.left(), contents.top(), width, contents.height() });
    }
}

void SuPlainTextEdit::refreshGutter()
{
    updateLineNumberAreaWidth();
    if (mLineNumberArea)
    {
        mLineNumberArea->raise();
        mLineNumberArea->update();
    }
}

void SuPlainTextEdit::updateLineNumberArea(const QRect& rect, int dy)
{
    updateFoldPlaceholders();

    if (!gutterVisible())
    {
        return;
    }

    if (dy != 0)
    {
        mLineNumberArea->scroll(0, dy);
    }
    else
    {
        mLineNumberArea->update(0, rect.y(), mLineNumberArea->width(), rect.height());
    }

    if (rect.contains(viewport()->rect()))
    {
        updateLineNumberAreaWidth();
    }
}

} // namespace

class SuPlainTextViewerPrivate
{
public:
    struct ToolTipEntry
    {
        int priority { 0 };
        quint64 sequence { 0 };
        SuToolTipHandler handler;
    };

    explicit SuPlainTextViewerPrivate(SuPlainTextViewer* owner);

public:
    SuPlainTextViewer* owner;
    SuPlainTextEdit* edit { nullptr };
    SuOverviewRuler* ruler { nullptr };
    bool currentLineHighlighted { false };
    bool paletteUpdatePending { false };
    bool overviewRulerVisible { false };
    QMap<QString, QList<SuTextDecoration>> decorations;
    QMap<QString, QList<SuOverviewMark>> overviewMarks;
    QHash<QString, ToolTipEntry> toolTipHandlers;
    quint64 toolTipSequence { 0 };
    QMetaObject::Connection contentsChangeConnection;

    void bindDocument(QTextDocument* document);
    void adjustDecorationsForChange(int position, int charsRemoved, int charsAdded);
    void rebuildOverviewMarks();
};

SuPlainTextViewerPrivate::SuPlainTextViewerPrivate(SuPlainTextViewer* owner) :
    owner { owner }
{
    edit = new SuPlainTextEdit { owner, owner };
    edit->setFrameShape(QFrame::NoFrame);
    edit->setTabChangesFocus(false);

    // A plain text viewer is a code/output surface: without an explicit font it is monospace.
    edit->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));

    ruler = new SuOverviewRuler { owner };
    ruler->setScrollArea(edit);
    ruler->hide();

    attachOverlayScrollBar(edit, owner);

    QObject::connect(edit, &QPlainTextEdit::cursorPositionChanged, owner, &SuTextViewer::cursorPositionChanged);
    // SuTextViewer::textChanged means "the text was edited". QPlainTextEdit::textChanged also
    // fires for format-only syntax repaints (QSyntaxHighlighter emits contentsChanged), and those
    // repaints must not run the editor's text-edit work (pair matching over the document,
    // occurrences, action refresh). The document's contentsChange is the reliable text-edit
    // signal once the plain-text layout is installed.
    QObject::connect(edit, &QPlainTextEdit::modificationChanged, owner, &SuTextViewer::modificationChanged);
    QObject::connect(edit, &QPlainTextEdit::undoAvailable, owner, &SuTextViewer::undoAvailable);
    QObject::connect(edit, &QPlainTextEdit::redoAvailable, owner, &SuTextViewer::redoAvailable);
    QObject::connect(edit, &QPlainTextEdit::selectionChanged, owner, &SuTextViewer::selectionChanged);
    QObject::connect(edit->verticalScrollBar(), &QScrollBar::valueChanged, owner, [owner]()
    {
        emit owner->viewportChanged();
    });
    QObject::connect(edit->verticalScrollBar(), &QScrollBar::rangeChanged, owner, [owner]()
    {
        emit owner->viewportChanged();
    });
    QObject::connect(edit, &QPlainTextEdit::blockCountChanged, owner, [this](int blockCount)
    {
        if (ruler)
        {
            ruler->setBlockCount(blockCount);
        }
    });
    QObject::connect(ruler, &SuOverviewRuler::markClicked, owner, &SuTextViewer::overviewMarkClicked);

    bindDocument(edit->document());
}

void SuPlainTextViewerPrivate::bindDocument(QTextDocument* document)
{
    QObject::disconnect(contentsChangeConnection);
    if (!document)
    {
        return;
    }
    // Edit the stored ranges before textChanged runs: decorations are otherwise anchored to
    // absolute character offsets and keep highlighting unrelated text after an insertion or
    // deletion above them. The edit is the connection context, so deleting it in the viewer
    // destructor also drops this connection before impl goes away.
    contentsChangeConnection = QObject::connect(document, &QTextDocument::contentsChange, edit,
                                                [this](int position, int charsRemoved, int charsAdded)
    {
        adjustDecorationsForChange(position, charsRemoved, charsAdded);
        emit owner->textChanged();
    });
}

void SuPlainTextViewerPrivate::adjustDecorationsForChange(int position, int charsRemoved, int charsAdded)
{
    if ((charsRemoved == 0 && charsAdded == 0) || (decorations.isEmpty() && overviewMarks.isEmpty()))
    {
        return;
    }

    const int delta = charsAdded - charsRemoved;
    const int removedEnd = position + charsRemoved;

    // The two ends of a range anchor differently. Insertion exactly at the start pushes the
    // whole range right (the match text moved), while insertion exactly at the end stays outside
    // it (typing after a hit does not extend the highlight). The separate mappers express that
    // without re-resolving the owner's line/column snapshot.
    //
    // A multi-cursor edit block (rename, Replace All, a multi-line comment toggle) reaches this
    // handler as one coalesced range covering every edit in the block. A decoration that starts
    // inside that range cannot be mapped from the aggregate: the old mapper collapsed its start
    // to the block's left edge while a decoration ending at the block's right edge kept that
    // edge, stretching the last search hit over the whole block. Drop such a decoration (except
    // one that starts on the block's left edge and extends past it); its owner republishes the
    // exact range on its next update.
    const auto mapStart = [position, removedEnd, delta](int value)
    {
        if (value < position)
        {
            return value;
        }
        if (value >= removedEnd)
        {
            return value + delta;
        }
        return position;
    };
    const auto mapEnd = [position, removedEnd, delta](int value)
    {
        if (value <= position)
        {
            return value;
        }
        if (value >= removedEnd)
        {
            return value + delta;
        }
        return position;
    };

    for (auto ownerIt = decorations.begin(); ownerIt != decorations.end();)
    {
        QList<SuTextDecoration>& ownerDecorations = ownerIt.value();
        for (int index = ownerDecorations.size() - 1; index >= 0; --index)
        {
            SuTextDecoration& decoration = ownerDecorations[index];
            if (decoration.fullWidth)
            {
                // A full-width decoration anchors to a block; only a change above the block
                // shifts it. Changes inside the line do not move its start.
                if (decoration.start > position)
                {
                    decoration.start += delta;
                }
                continue;
            }

            if (decoration.length <= 0)
            {
                ownerDecorations.removeAt(index);
                continue;
            }

            if (charsRemoved > 0 && decoration.start >= position && decoration.start < removedEnd &&
                (decoration.start > position || decoration.start + decoration.length <= removedEnd))
            {
                ownerDecorations.removeAt(index);
                continue;
            }

            const int start = mapStart(decoration.start);
            const int end = mapEnd(decoration.start + decoration.length);
            if (end <= start)
            {
                ownerDecorations.removeAt(index);
            }
            else
            {
                decoration.start = start;
                decoration.length = end - start;
            }
        }
        if (ownerDecorations.isEmpty())
        {
            ownerIt = decorations.erase(ownerIt);
        }
        else
        {
            ++ownerIt;
        }
    }

    // The overview ruler positions marks by block and remembers the character offset for a
    // precise click. Shift the offset and re-resolve its block; marks without an offset keep
    // their block until their owner republishes.
    if (!overviewMarks.isEmpty())
    {
        for (auto ownerIt = overviewMarks.begin(); ownerIt != overviewMarks.end();)
        {
            QList<SuOverviewMark> kept;
            kept.reserve(ownerIt.value().size());
            for (SuOverviewMark mark : ownerIt.value())
            {
                if (mark.position < 0)
                {
                    kept.append(mark);
                    continue;
                }
                // A mark inside a coalesced edit block lost the text it pointed at; collapsing
                // it onto the block's left edge would move every hit to the first edited line.
                if (charsRemoved > 0 && mark.position >= position && mark.position < removedEnd)
                {
                    continue;
                }
                mark.position = mapStart(mark.position);
                const QTextBlock block = edit->document()->findBlock(mark.position);
                if (block.isValid())
                {
                    mark.block = block.blockNumber();
                }
                kept.append(mark);
            }
            if (kept.isEmpty())
            {
                ownerIt = overviewMarks.erase(ownerIt);
            }
            else
            {
                *ownerIt = kept;
                ++ownerIt;
            }
        }
        rebuildOverviewMarks();
    }
}

void SuPlainTextViewerPrivate::rebuildOverviewMarks()
{
    struct Entry
    {
        SuOverviewMark mark;
        QList<QPair<int, QString>> toolTips;
    };

    QHash<int, Entry> byBlock;
    for (auto ownerIt = overviewMarks.cbegin(); ownerIt != overviewMarks.cend(); ++ownerIt)
    {
        for (const SuOverviewMark& mark : ownerIt.value())
        {
            auto entry = byBlock.find(mark.block);
            if (entry == byBlock.end())
            {
                Entry created;
                created.mark = mark;
                if (!mark.toolTip.isEmpty())
                {
                    created.toolTips.append({ static_cast<int>(mark.kind), mark.toolTip });
                }
                byBlock.insert(mark.block, created);
                continue;
            }

            if (!mark.toolTip.isEmpty())
            {
                entry->toolTips.append({ static_cast<int>(mark.kind), mark.toolTip });
            }
            // Equal kinds keep the first owner's mark, which keeps the merge stable across
            // repaints; a stronger kind replaces the color but not the aggregated tooltips.
            if (static_cast<int>(mark.kind) > static_cast<int>(entry->mark.kind))
            {
                entry->mark = mark;
            }
        }
    }

    QList<SuOverviewMark> merged;
    merged.reserve(byBlock.size());
    for (auto entry = byBlock.begin(); entry != byBlock.end(); ++entry)
    {
        SuOverviewMark mark = entry->mark;
        std::sort(entry->toolTips.begin(), entry->toolTips.end(),
                  [](const QPair<int, QString>& left, const QPair<int, QString>& right)
        {
            return left.first < right.first;
        });

        // Problems and the editor's search/occurrence owners contribute rich text, other owners
        // may contribute plain text. Normalize the whole tooltip to rich text so a mixed block
        // renders as separate lines instead of showing escaped markup or collapsing newlines.
        QStringList lines;
        // The ruler has no line concept, but the viewer knows the block, so every merged mark
        // names its 1-based line. The bold header comes first even when no owner supplied a
        // tooltip, which makes hovering any mark show where it points.
        const QString headerText = SuPlainTextViewer::tr("Line %1").arg(entry->mark.block + 1).toHtmlEscaped();
        const QString lineHeader = QStringLiteral("<b>%1</b>").arg(headerText);
        lines.append(lineHeader);
        for (const QPair<int, QString>& tip : entry->toolTips)
        {
            QString line = tip.second;
            if (!Qt::mightBeRichText(line))
            {
                line = line.toHtmlEscaped();
                line.replace(QLatin1Char('\n'), QStringLiteral("<br>"));
            }
            if (!lines.contains(line))
            {
                lines.append(line);
            }
        }
        mark.toolTip = lines.join(QStringLiteral("<br>"));
        merged.append(mark);
    }

    std::sort(merged.begin(), merged.end(), [](const SuOverviewMark& left, const SuOverviewMark& right)
    {
        return left.block < right.block;
    });
    if (ruler)
    {
        ruler->setMarks(merged);
    }
}

SuPlainTextViewer::SuPlainTextViewer(QWidget* parent) :
    SuTextViewer { parent }, impl { new SuPlainTextViewerPrivate { this } }
{
    // The text and the overview ruler share one row; the ruler is a sibling of the edit, so the
    // overlay scroll bar stays between the text and the rail without touching the text layout.
    auto* row = new QWidget { this };
    auto* rowLayout = new QHBoxLayout { row };
    rowLayout->setContentsMargins(0, 0, 0, 0);
    rowLayout->setSpacing(0);
    rowLayout->addWidget(impl->edit, 1);
    rowLayout->addWidget(impl->ruler, 0);

    auto* layout = new QVBoxLayout { this };
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addWidget(row, 1);

    // The view hands focus to the viewer; the wrapped edit is what actually takes it.
    setFocusProxy(impl->edit);

    connect(impl->edit, &QPlainTextEdit::cursorPositionChanged, this, [this]()
    {
        updateExtraSelections();
    });
    connect(impl->edit, &QPlainTextEdit::textChanged, this, [this]()
    {
        updateExtraSelections();
    });
    impl->edit->setFoldClickHandler([this](int blockNumber)
    {
        emit foldMarkerClicked(blockNumber);
    });
    impl->edit->setGutterClickHandler([this](int blockNumber)
    {
        emit gutterMarkClicked(blockNumber);
    });
    impl->edit->viewport()->installEventFilter(this);
}

SuPlainTextViewer::~SuPlainTextViewer()
{
    if (impl->edit && impl->edit->viewport())
    {
        impl->edit->viewport()->removeEventFilter(this);
    }
    // The edit must go before the document does: it holds a borrowed document that SuDocument
    // owns, and Qt's edit dereferences it while tearing down. Delete it before impl as well:
    // QPlainTextEdit can emit textChanged/cursorPositionChanged while it tears down, and the
    // viewer's lambdas for those signals read impl. The edit is a child of this viewer, so this
    // also removes it from the child list instead of leaving the base destructor to delete it
    // after impl is gone.
    if (impl->edit)
    {
        // Cut the edit's signals to this viewer first: textChanged/cursorPositionChanged can
        // fire while QPlainTextEdit tears its document down, and the viewer's handlers would
        // then read impl (or the half-destroyed edit).
        QObject::disconnect(impl->edit, nullptr, this, nullptr);
        delete impl->edit;
        impl->edit = nullptr;
    }
    delete impl;
}

void SuPlainTextViewer::setDocument(QTextDocument* document)
{
    // Fold markers and their previews belong to the document that was bound before.
    const bool documentChanged = impl->edit->document() != document;

    if (!document)
    {
        impl->edit->setDocument(nullptr);
        impl->bindDocument(impl->edit->document());
        if (documentChanged)
        {
            impl->edit->setFoldMarkers({});
        }
        impl->ruler->setBlockCount(0);
        updateExtraSelections();
        return;
    }

    // QPlainTextEdit refuses any document whose layout is not a QPlainTextDocumentLayout, so the
    // viewer installs one; the document layer stays independent of the presentation.
    if (!qobject_cast<QPlainTextDocumentLayout*>(document->documentLayout()))
    {
        document->setDocumentLayout(new QPlainTextDocumentLayout { document });
    }

    impl->edit->setDocument(document);
    impl->bindDocument(document);

    // QPlainTextEdit lays text out with the document's default font; a document created
    // elsewhere (SuDocument's QTextDocument) still carries the application font, so binding
    // has to hand it the viewer's font or the text renders proportional.
    document->setDefaultFont(impl->edit->font());
    impl->ruler->setBlockCount(impl->edit->blockCount());

    if (documentChanged)
    {
        impl->edit->setFoldMarkers({});
    }
    updateExtraSelections();
}

QTextDocument* SuPlainTextViewer::document() const
{
    return impl->edit->document();
}

QTextCursor SuPlainTextViewer::textCursor() const
{
    return impl->edit->textCursor();
}

void SuPlainTextViewer::setTextCursor(const QTextCursor& cursor)
{
    impl->edit->setTextCursor(cursor);
}

void SuPlainTextViewer::undo()
{
    impl->edit->undo();
}

void SuPlainTextViewer::redo()
{
    impl->edit->redo();
}

void SuPlainTextViewer::cut()
{
    impl->edit->cut();
}

void SuPlainTextViewer::copy()
{
    impl->edit->copy();
}

void SuPlainTextViewer::paste()
{
    impl->edit->paste();
}

void SuPlainTextViewer::selectAll()
{
    impl->edit->selectAll();
}

void SuPlainTextViewer::deleteSelection()
{
    QTextCursor cursor = impl->edit->textCursor();
    cursor.removeSelectedText();
}

bool SuPlainTextViewer::canPaste() const
{
    return impl->edit->canPaste();
}

bool SuPlainTextViewer::hasSelection() const
{
    return impl->edit->textCursor().hasSelection();
}

bool SuPlainTextViewer::isUndoAvailable() const
{
    return impl->edit->document() && impl->edit->document()->isUndoAvailable();
}

bool SuPlainTextViewer::isRedoAvailable() const
{
    return impl->edit->document() && impl->edit->document()->isRedoAvailable();
}

bool SuPlainTextViewer::isReadOnly() const
{
    return impl->edit->isReadOnly();
}

void SuPlainTextViewer::setReadOnly(bool readOnly)
{
    impl->edit->setReadOnly(readOnly);

    // QPlainTextEdit::setReadOnly() narrows the interaction flags to TextSelectableByMouse, and
    // Qt routes Home/End/Ctrl+Home/Ctrl+End (and keyboard selection) through
    // TextSelectableByKeyboard. Without it a read-only surface — the build console, a document
    // that is too large to edit — cannot move the caret with the keyboard at all, so the
    // read-only view keeps keyboard navigation while rejecting edits.
    if (readOnly)
    {
        impl->edit->setTextInteractionFlags(Qt::TextSelectableByMouse | Qt::TextSelectableByKeyboard);
    }
}

int SuPlainTextViewer::positionAt(const QPoint& viewportPosition) const
{
    return impl->edit->cursorForPosition(viewportPosition).position();
}

QWidget* SuPlainTextViewer::inputWidget() const
{
    return impl->edit;
}

QWidget* SuPlainTextViewer::viewportWidget() const
{
    return impl->edit->viewport();
}

QRect SuPlainTextViewer::cursorRect() const
{
    return impl->edit->cursorRect();
}

void SuPlainTextViewer::setCursorStyle(SuCursorStyle style)
{
    impl->edit->setCursorStyle(style);
}

SuTextViewer::SuCursorStyle SuPlainTextViewer::cursorStyle() const
{
    return impl->edit->cursorStyle();
}

QRect SuPlainTextViewer::cursorCellRect() const
{
    return impl->edit->cursorCellRect();
}

void SuPlainTextViewer::setFont(const QFont& font)
{
    impl->edit->setFont(font);
    if (QTextDocument* document = impl->edit->document())
    {
        document->setDefaultFont(font);
    }
    // The fold previews bake this font into their tooltip HTML and their box geometry.
    impl->edit->refreshFoldPreviewLayout();
    impl->edit->refreshGutter();
}

QFont SuPlainTextViewer::font() const
{
    return impl->edit->font();
}

void SuPlainTextViewer::setEditorTheme(const SuEditorTheme& theme)
{
    QPalette colors = palette();
    colors.setColor(QPalette::Base, theme.background());
    colors.setColor(QPalette::Text, theme.foreground());
    colors.setColor(QPalette::Highlight, theme.selectionBackground());
    colors.setColor(QPalette::HighlightedText, theme.selectionForeground());
    colors.setColor(QPalette::AlternateBase, theme.currentLine());
    colors.setColor(QPalette::Mid, theme.lineNumber());
    colors.setColor(QPalette::Window, theme.gutterBackground());
    colors.setColor(QPalette::Button, theme.rulerBackground());
    setPalette(colors);
    if (impl->edit)
    {
        impl->edit->setPalette(colors);
        impl->edit->setEditorTheme(theme);
    }
}

void SuPlainTextViewer::setTabStopDistance(qreal distance)
{
    impl->edit->setTabStopDistance(distance);
}

void SuPlainTextViewer::setCurrentLineHighlighted(bool highlighted)
{
    if (impl->currentLineHighlighted == highlighted)
    {
        return;
    }

    impl->currentLineHighlighted = highlighted;
    updateExtraSelections();
}

bool SuPlainTextViewer::isCurrentLineHighlighted() const
{
    return impl->currentLineHighlighted;
}

void SuPlainTextViewer::centerCursor()
{
    impl->edit->centerCursor();
}

void SuPlainTextViewer::setLineNumbersVisible(bool visible)
{
    impl->edit->setLineNumbersVisible(visible);
}

bool SuPlainTextViewer::lineNumbersVisible() const
{
    return impl->edit->lineNumbersVisible();
}

void SuPlainTextViewer::setLineNumberLabelProvider(SuLineNumberLabelProvider provider)
{
    impl->edit->setLineNumberLabelProvider(std::move(provider));
}

QString SuPlainTextViewer::lineNumberLabel(int blockNumber) const
{
    return impl->edit->lineNumberLabel(blockNumber);
}

void SuPlainTextViewer::setLineNumberWidthHint(int characters)
{
    impl->edit->setLineNumberWidthHint(characters);
}

void SuPlainTextViewer::setDecorations(const QString& owner, const QList<SuTextDecoration>& decorations)
{
    if (owner.isEmpty())
    {
        return;
    }

    if (decorations.isEmpty())
    {
        impl->decorations.remove(owner);
    }
    else
    {
        impl->decorations.insert(owner, decorations);
    }
    updateExtraSelections();
}

void SuPlainTextViewer::setFoldMarkers(const QList<SuFoldMarker>& markers)
{
    QHash<int, SuFoldMarker> byBlock;
    byBlock.reserve(markers.size());
    for (const SuFoldMarker& marker : markers)
    {
        byBlock.insert(marker.block, marker);
    }
    impl->edit->setFoldMarkers(byBlock);
}

void SuPlainTextViewer::setFoldPreviewHighlighter(std::function<SuTextHighlightSpans(const QString& text)> highlighter)
{
    impl->edit->setFoldPreviewHighlighter(std::move(highlighter));
}

QList<SuTextDecoration> SuPlainTextViewer::decorations(const QString& owner) const
{
    return impl->decorations.value(owner);
}

void SuPlainTextViewer::clearDecorations(const QString& owner)
{
    if (impl->decorations.remove(owner) > 0)
    {
        updateExtraSelections();
    }
}

void SuPlainTextViewer::setGutterMarks(const QString& owner, const QList<SuGutterMark>& marks)
{
    if (owner.isEmpty())
    {
        return;
    }
    impl->edit->setGutterMarks(owner, marks);
}

QList<SuGutterMark> SuPlainTextViewer::gutterMarks(const QString& owner) const
{
    return impl->edit->gutterMarks(owner);
}

void SuPlainTextViewer::clearGutterMarks(const QString& owner)
{
    impl->edit->clearGutterMarks(owner);
}

void SuPlainTextViewer::setLineChangeBars(const QString& owner, const QList<SuLineChangeBar>& bars)
{
    if (owner.isEmpty())
    {
        return;
    }
    impl->edit->setLineChangeBars(owner, bars);
}

void SuPlainTextViewer::setInlineAnnotations(const QString& owner, const QHash<int, SuInlineAnnotation>& annotations)
{
    if (owner.isEmpty())
    {
        return;
    }
    impl->edit->setInlineAnnotations(owner, annotations);
}

void SuPlainTextViewer::clearInlineAnnotations(const QString& owner)
{
    impl->edit->clearInlineAnnotations(owner);
}

QHash<int, SuInlineAnnotation> SuPlainTextViewer::inlineAnnotations(const QString& owner) const
{
    return impl->edit->inlineAnnotations(owner);
}

QList<SuLineChangeBar> SuPlainTextViewer::lineChangeBars(const QString& owner) const
{
    return impl->edit->lineChangeBars(owner);
}

void SuPlainTextViewer::clearLineChangeBars(const QString& owner)
{
    impl->edit->clearLineChangeBars(owner);
}

void SuPlainTextViewer::setOverviewMarks(const QString& owner, const QList<SuOverviewMark>& marks)
{
    if (owner.isEmpty())
    {
        return;
    }

    if (marks.isEmpty())
    {
        clearOverviewMarks(owner);
        return;
    }

    impl->overviewMarks.insert(owner, marks);
    impl->rebuildOverviewMarks();
}

QList<SuOverviewMark> SuPlainTextViewer::overviewMarks(const QString& owner) const
{
    return impl->overviewMarks.value(owner);
}

void SuPlainTextViewer::clearOverviewMarks(const QString& owner)
{
    if (impl->overviewMarks.remove(owner) > 0)
    {
        impl->rebuildOverviewMarks();
    }
}

void SuPlainTextViewer::setOverviewRulerVisible(bool visible)
{
    if (impl->overviewRulerVisible == visible)
    {
        return;
    }

    impl->overviewRulerVisible = visible;
    impl->ruler->setVisible(visible);
    if (visible)
    {
        impl->ruler->setBlockCount(impl->edit->blockCount());
        impl->ruler->update();
    }
}

bool SuPlainTextViewer::isOverviewRulerVisible() const
{
    return impl->overviewRulerVisible;
}

void SuPlainTextViewer::setDiagnosticsColumnVisible(bool visible)
{
    impl->edit->setDiagnosticsColumnVisible(visible);
}

bool SuPlainTextViewer::diagnosticsColumnVisible() const
{
    return impl->edit->diagnosticsColumnVisible();
}

void SuPlainTextViewer::addToolTipHandler(const QString& owner, int priority, SuToolTipHandler handler)
{
    if (owner.isEmpty() || !handler)
    {
        return;
    }

    impl->toolTipHandlers.insert(
        owner, SuPlainTextViewerPrivate::ToolTipEntry { priority, ++impl->toolTipSequence, std::move(handler) });
}

void SuPlainTextViewer::removeToolTipHandler(const QString& owner)
{
    impl->toolTipHandlers.remove(owner);
}

bool SuPlainTextViewer::eventFilter(QObject* watched, QEvent* event)
{
    if (impl && impl->edit && watched == impl->edit->viewport() && event->type() == QEvent::Resize)
    {
        emit viewportChanged();
    }
    if (impl && impl->edit && watched == impl->edit->viewport() && event->type() == QEvent::ToolTip)
    {
        auto* help = static_cast<QHelpEvent*>(event);
        QList<SuPlainTextViewerPrivate::ToolTipEntry> entries = impl->toolTipHandlers.values();
        std::sort(
            entries.begin(), entries.end(),
            [](const SuPlainTextViewerPrivate::ToolTipEntry& lhs, const SuPlainTextViewerPrivate::ToolTipEntry& rhs)
        {
            if (lhs.priority != rhs.priority)
            {
                return lhs.priority > rhs.priority;
            }
            return lhs.sequence > rhs.sequence;
        });
        for (const auto& entry : entries)
        {
            if (entry.handler && entry.handler(help->pos(), help->globalPos()))
            {
                return true;
            }
        }
        return false;
    }

    return QWidget::eventFilter(watched, event);
}

void SuPlainTextViewer::updateExtraSelections()
{
    if (!impl->edit)
    {
        return;
    }

    // One list: the current line goes first, and future decorations (find hits, diagnostics)
    // are merged here instead of calling setExtraSelections() from their own owners.
    QList<QTextEdit::ExtraSelection> selections;
    if (impl->currentLineHighlighted)
    {
        if (QTextDocument* document = impl->edit->document())
        {
            const QPalette palette = impl->edit->palette();
            // The theme's currentLine color is the explicit tint for this row. It used to be
            // the selection color at alpha 28-36, which was invisible on both themes; painting
            // the theme color at full strength makes the row visible without changing its hue.
            const QColor background = palette.color(QPalette::AlternateBase);

            QTextEdit::ExtraSelection currentLine;
            currentLine.cursor = QTextCursor { document->findBlock(impl->edit->textCursor().position()) };
            currentLine.cursor.clearSelection();
            currentLine.format.setBackground(background);
            currentLine.format.setProperty(QTextFormat::FullWidthSelection, true);
            selections.append(currentLine);
        }
    }

    QTextDocument* document = impl->edit->document();
    if (document)
    {
        const int lastPosition = qMax(0, document->characterCount() - 1);
        for (auto owner = impl->decorations.cbegin(); owner != impl->decorations.cend(); ++owner)
        {
            for (const SuTextDecoration& decoration : owner.value())
            {
                if (decoration.fullWidth)
                {
                    const QTextBlock block = document->findBlock(decoration.start);
                    if (!block.isValid())
                    {
                        continue;
                    }
                    QTextEdit::ExtraSelection selection;
                    selection.cursor = QTextCursor { block };
                    selection.cursor.clearSelection();
                    if (decoration.background.isValid())
                    {
                        selection.format.setBackground(decoration.background);
                    }
                    selection.format.setProperty(QTextFormat::FullWidthSelection, true);
                    selections.append(selection);
                    continue;
                }

                if (decoration.length <= 0)
                {
                    continue;
                }

                const int start = qBound(0, decoration.start, lastPosition);
                const int end = qBound(start, decoration.start + decoration.length, lastPosition);
                if (start == end)
                {
                    continue;
                }

                QTextEdit::ExtraSelection selection;
                selection.cursor = QTextCursor { document };
                selection.cursor.setPosition(start);
                selection.cursor.setPosition(end, QTextCursor::KeepAnchor);
                if (decoration.background.isValid())
                {
                    selection.format.setBackground(decoration.background);
                }
                if (decoration.foreground.isValid())
                {
                    selection.format.setForeground(decoration.foreground);
                }
                switch (decoration.underline)
                {
                case SuUnderlineStyle::Single:
                    selection.format.setUnderlineStyle(QTextCharFormat::SingleUnderline);
                    break;
                case SuUnderlineStyle::Wave:
                    selection.format.setUnderlineStyle(QTextCharFormat::WaveUnderline);
                    break;
                case SuUnderlineStyle::Dotted:
                    selection.format.setUnderlineStyle(QTextCharFormat::DotLine);
                    break;
                case SuUnderlineStyle::None:
                    break;
                }
                if (decoration.underlineColor.isValid())
                {
                    selection.format.setUnderlineColor(decoration.underlineColor);
                }
                selections.append(selection);
            }
        }
    }

    impl->edit->setExtraSelections(selections);
}

void SuPlainTextViewer::changeEvent(QEvent* event)
{
    if (event->type() == QEvent::LanguageChange)
    {
        retranslateUi();
    }

    if (event->type() == QEvent::PaletteChange || event->type() == QEvent::ApplicationPaletteChange ||
        event->type() == QEvent::StyleChange || event->type() == QEvent::FontChange)
    {
        // A theme switch repolishes every widget and delivers a burst of StyleChange events per
        // viewer (one per stylesheet pass), on top of the PaletteChange. Repairing the theme once
        // per burst is enough; doing the extra selections and telling the decoration owners
        // (Problems remap, diff colors, ...) on every event makes the switch scale with the
        // number of open editors. Coalesce to a single deferred update instead.
        if (!impl->paletteUpdatePending)
        {
            impl->paletteUpdatePending = true;
            // Hidden editors do not paint, so their repair waits until the tab is shown; a
            // theme switch then costs only the visible editors, not every open file.
            if (isVisible())
            {
                QTimer::singleShot(0, this, [this]()
                {
                    if (!isVisible())
                    {
                        // Still hidden: keep the pending flag for showEvent().
                        return;
                    }
                    impl->paletteUpdatePending = false;
                    updateExtraSelections();
                    emit paletteChanged();
                });
            }
        }
    }

    QWidget::changeEvent(event);
}

void SuPlainTextViewer::retranslateUi()
{
    if (impl)
    {
        // The overview ruler caches the merged tooltip text, including the translated "Line N"
        // heading. Rebuild it from the current marks without touching the document or selection.
        impl->rebuildOverviewMarks();
    }
}

void SuPlainTextViewer::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);
    if (impl && impl->paletteUpdatePending)
    {
        // A theme switch happened while this editor's tab was hidden; repair the colors now.
        impl->paletteUpdatePending = false;
        updateExtraSelections();
        emit paletteChanged();
    }
}

void SuPlainTextViewer::setWordWrap(bool wrap)
{
    if (wordWrap() == wrap)
    {
        return;
    }
    impl->edit->setLineWrapMode(wrap ? QPlainTextEdit::WidgetWidth : QPlainTextEdit::NoWrap);
    impl->edit->refreshGutter();
}

bool SuPlainTextViewer::wordWrap() const
{
    return impl && impl->edit && impl->edit->lineWrapMode() != QPlainTextEdit::NoWrap;
}

void SuPlainTextViewer::setWhitespaceVisible(bool visible)
{
    if (!impl || !impl->edit)
    {
        return;
    }
    QTextDocument* document = impl->edit->document();
    if (!document)
    {
        return;
    }

    QTextOption option = document->defaultTextOption();
    const bool current = option.flags().testFlag(QTextOption::ShowTabsAndSpaces);
    if (current == visible)
    {
        return;
    }
    option.setFlags(visible ? (option.flags() | QTextOption::ShowTabsAndSpaces) :
                              (option.flags() & ~QTextOption::ShowTabsAndSpaces));
    document->setDefaultTextOption(option);
}

bool SuPlainTextViewer::whitespaceVisible() const
{
    if (!impl || !impl->edit || !impl->edit->document())
    {
        return false;
    }
    return impl->edit->document()->defaultTextOption().flags().testFlag(QTextOption::ShowTabsAndSpaces);
}

void SuPlainTextViewer::scrollToBottom()
{
    QScrollBar* bar = impl->edit->verticalScrollBar();
    bar->setValue(bar->maximum());
}

bool SuPlainTextViewer::isScrolledToBottom() const
{
    const QScrollBar* bar = impl->edit->verticalScrollBar();
    return bar->value() >= bar->maximum();
}

QPair<int, int> SuPlainTextViewer::visibleBlockRange() const
{
    return impl && impl->edit ? impl->edit->visibleBlockRange() : QPair<int, int> { -1, -1 };
}

SuViewerState SuPlainTextViewer::viewState() const
{
    return impl->edit->viewState();
}

QMenu* SuPlainTextViewer::createContextMenu()
{
    QMenu* menu = impl->edit->createStandardContextMenu();
    if (!menu)
    {
        return nullptr;
    }

    const QList<QAction*> actions = menu->actions();
    for (QAction* action : actions)
    {
        const QLatin1String iconName = contextMenuIcon(action->objectName());
        if (!iconName.isEmpty())
        {
            action->setIcon(SuIcons::icon(iconName));
        }
    }

    emit contextMenuAboutToShow(menu);
    return menu;
}

void SuPlainTextViewer::restoreViewState(const SuViewerState& state)
{
    impl->edit->restoreViewState(state);
}

QT_END_NAMESPACE
