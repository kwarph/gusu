// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuHtmlView.h"

#include "SuHtmlContainer.h"

#include <QAction>
#include <QApplication>
#include <QClipboard>
#include <QContextMenuEvent>
#include <QCursor>
#include <QElapsedTimer>
#include <QFontMetrics>
#include <QKeyEvent>
#include <QKeySequence>
#include <QList>
#include <QMenu>
#include <QMouseEvent>
#include <QPaintEvent>
#include <QPainter>
#include <QResizeEvent>
#include <QScrollBar>
#include <QTimer>
#include <QWheelEvent>

#include <litehtml.h>
#include <litehtml/render_item.h>

#include <algorithm>
#include <cmath>
#include <functional>

namespace
{
constexpr int kScrollStep = 40;
constexpr int kMinZoomPercent = 50;
constexpr int kMaxZoomPercent = 300;
constexpr int kZoomStepPercent = 10;

bool actionMatchesKey(const QAction* action, const QKeyEvent* event)
{
    if (!action)
    {
        return false;
    }
    const QKeySequence pressed { event->keyCombination() };
    for (const QKeySequence& sequence : action->shortcuts())
    {
        if (sequence == pressed)
        {
            return true;
        }
    }
    return false;
}

litehtml::mouse_modifiers modifierMask(Qt::KeyboardModifiers modifiers)
{
    litehtml::mouse_modifiers mask = litehtml::mouse_modifier_none;
    if (modifiers & Qt::ShiftModifier)
    {
        mask = mask | litehtml::mouse_modifier_shift;
    }
    if (modifiers & Qt::ControlModifier)
    {
        mask = mask | litehtml::mouse_modifier_ctrl;
    }
    return mask;
}

litehtml::element::ptr findElementByAnchor(const litehtml::element::ptr& element, const QString& anchor)
{
    if (!element)
    {
        return {};
    }
    const char* id = element->get_attr("id");
    if (id && QString::fromUtf8(id) == anchor)
    {
        return element;
    }
    const char* name = element->get_attr("name");
    if (name && QString::fromUtf8(name) == anchor)
    {
        return element;
    }
    for (const litehtml::element::ptr& child : element->children())
    {
        if (litehtml::element::ptr found = findElementByAnchor(child, anchor))
        {
            return found;
        }
    }
    return {};
}

struct HtmlFindLeaf
{
    litehtml::element::ptr element;
    QString text;
    int start { 0 };
};

bool isBlockDisplay(litehtml::style_display display)
{
    return display == litehtml::display_block || display == litehtml::display_list_item ||
           display == litehtml::display_table || display == litehtml::display_table_cell ||
           display == litehtml::display_table_caption || display == litehtml::display_flex ||
           display == litehtml::display_grid;
}

bool isFindWordCharacter(QChar character)
{
    return character.isLetterOrNumber() || character == QLatin1Char('_');
}

bool isWholeWordFind(const QString& text, int start, int length)
{
    const bool leftOk = start <= 0 || !isFindWordCharacter(text.at(start - 1));
    const bool rightOk = start + length >= text.size() || !isFindWordCharacter(text.at(start + length));
    return leftOk && rightOk;
}

// Builds the text used by plainText() and in-page search. Text nodes are concatenated in document
// order; block boundaries and <br> contribute a newline so words across blocks do not run together.
void collectHtmlText(const litehtml::element::ptr& element, QString& buffer, QList<HtmlFindLeaf>* leaves)
{
    if (!element || element->is_in_display_none_subtree())
    {
        return;
    }
    if (element->css().get_visibility() != litehtml::visibility_visible)
    {
        return;
    }
    if (element->is_break())
    {
        buffer.append(QLatin1Char('\n'));
        return;
    }
    if (element->is_text())
    {
        // Line layout folds whitespace text nodes into line breaks by marking their render item
        // as skipped. The text is still part of the reading order and separates the inline
        // content on either side ("jump, other"), so do not drop it here. Hidden text is already
        // excluded by the display:none and visibility checks above.
        QString text;
        if (const std::string* rendered = element->rendered_text())
        {
            text = QString::fromStdString(*rendered);
        }
        else
        {
            std::string raw;
            element->get_text(raw);
            text = QString::fromStdString(raw);
        }
        if (text.isEmpty())
        {
            return;
        }
        const int start = static_cast<int>(buffer.size());
        buffer.append(text);
        if (leaves)
        {
            leaves->append(HtmlFindLeaf { element, text, start });
        }
        return;
    }
    const std::shared_ptr<litehtml::render_item> render = element->get_render_item();
    if (render && !render->is_visible())
    {
        return;
    }
    const bool block = isBlockDisplay(element->css().get_display());
    if (block)
    {
        buffer.append(QLatin1Char('\n'));
    }
    for (const litehtml::element::ptr& child : element->children())
    {
        collectHtmlText(child, buffer, leaves);
    }
    if (block)
    {
        buffer.append(QLatin1Char('\n'));
    }
}

bool isImageElement(const litehtml::element::ptr& element)
{
    const char* tagName = element ? element->get_tagName() : nullptr;
    return tagName && QString::fromUtf8(tagName).compare(QLatin1String("img"), Qt::CaseInsensitive) == 0;
}

// Finds the topmost image whose border box contains a document-space point. litehtml's own click
// callback receives the hit element (an <a> for a linked image), so Ctrl+click needs this small
// hit test to open the image without the link eating the click.
litehtml::element::ptr findImageElementAt(const litehtml::element::ptr& element, const QPointF& documentPosition)
{
    if (!element || element->is_in_display_none_subtree())
    {
        return {};
    }
    if (element->css().get_visibility() != litehtml::visibility_visible)
    {
        return {};
    }
    if (isImageElement(element))
    {
        const std::shared_ptr<litehtml::render_item> render = element->get_render_item();
        if (!render || !render->is_visible())
        {
            return {};
        }
        const litehtml::position placement = element->get_placement();
        const QRectF box { static_cast<float>(placement.x), static_cast<float>(placement.y),
                           static_cast<float>(placement.width), static_cast<float>(placement.height) };
        if (box.contains(documentPosition))
        {
            return element;
        }
    }
    litehtml::element::ptr found;
    for (const litehtml::element::ptr& child : element->children())
    {
        if (litehtml::element::ptr candidate = findImageElementAt(child, documentPosition))
        {
            found = candidate;
        }
    }
    return found;
}
} // namespace

class SuHtmlViewPrivate
{
public:
    explicit SuHtmlViewPrivate(SuHtmlView* interface) :
        owner { interface }
    {
    }

    qreal zoomFactor() const
    {
        return zoomPercent / 100.0;
    }

    QPointF toView(const QPointF& viewPosition) const
    {
        return viewPosition / zoomFactor();
    }

    QPointF toDocument(const QPointF& viewPosition) const
    {
        const qreal zoom = zoomFactor();
        return { viewPosition.x() / zoom + owner->horizontalScrollBar()->value() / zoom,
                 viewPosition.y() / zoom + owner->verticalScrollBar()->value() / zoom };
    }

    void updateViewport()
    {
        const qreal zoom = zoomFactor();
        container.setViewport(qRound(owner->horizontalScrollBar()->value() / zoom),
                              qRound(owner->verticalScrollBar()->value() / zoom),
                              qMax(1, qRound(owner->viewport()->width() / zoom)),
                              qMax(1, qRound(owner->viewport()->height() / zoom)));
    }

    QUrl imageUrlAt(const QPointF& viewPosition) const
    {
        if (!document)
        {
            return {};
        }
        const QPointF documentPosition = toDocument(viewPosition);
        const litehtml::element::ptr element = findImageElementAt(document->root(), documentPosition);
        if (!element)
        {
            return {};
        }
        const char* src = element->get_attr("src");
        if (!src || !*src)
        {
            return {};
        }
        QUrl url { QString::fromUtf8(src), QUrl::TolerantMode };
        if (url.isRelative() && baseUrl.isValid() && !baseUrl.isEmpty())
        {
            url = baseUrl.resolved(url);
        }
        return url;
    }

    void repaintDocumentRect(const litehtml::position& box)
    {
        const qreal zoom = zoomFactor();
        QRect rect { qRound(static_cast<float>(box.x) * zoom), qRound(static_cast<float>(box.y) * zoom),
                     qRound(static_cast<float>(box.width) * zoom),
                     qRound(static_cast<float>(box.height) * zoom) };
        // A selected text fragment paints its background across the line box, which is taller
        // than the fragment placement litehtml reports for the redraw. Repainting only that
        // placement leaves the top and bottom strips of the old selection behind until a full
        // viewport repaint (for example a scroll) clears them. Expand the damage vertically.
        constexpr int LineBoxMargin = 16;
        rect.adjust(0, -LineBoxMargin, 0, LineBoxMargin);
        rect.translate(-owner->horizontalScrollBar()->value(), -owner->verticalScrollBar()->value());
        owner->viewport()->update(rect);
    }

    void updateScrollBars()
    {
        const int contentHeight =
            document ? static_cast<int>(std::ceil(static_cast<float>(document->height()) * zoomFactor())) : 0;
        const int viewportHeight = owner->viewport()->height();
        QScrollBar* bar = owner->verticalScrollBar();
        bar->setSingleStep(kScrollStep);
        bar->setPageStep(viewportHeight);
        bar->setRange(0, std::max(0, contentHeight - viewportHeight));
    }

    void layout(bool force)
    {
        if (!document || inLayout)
        {
            return;
        }
        inLayout = true;
        updateViewport();
        const int width = owner->viewport()->width();
        const int height = owner->viewport()->height();
        if (width <= 0 || height <= 0)
        {
            renderedWidth = -1;
            renderedHeight = -1;
            inLayout = false;
            return;
        }
        if (force || width != renderedWidth || height != renderedHeight || zoomPercent != renderedZoomPercent)
        {
            const auto renderWidth =
                static_cast<litehtml::pixel_t>(static_cast<float>(width) / static_cast<float>(zoomFactor()));
            if (force)
            {
                document->render(renderWidth);
            }
            else
            {
                document->render_if_needed(renderWidth);
            }
            renderedWidth = width;
            renderedHeight = height;
            renderedZoomPercent = zoomPercent;
        }
        updateScrollBars();
        if (!findRanges.isEmpty())
        {
            recomputeFindRects();
        }
        owner->viewport()->update();
        inLayout = false;

        // Showing or hiding the vertical scrollbar changes the viewport width; lay out again at
        // the final width once the event loop delivered that resize.
        if (owner->viewport()->width() != renderedWidth || owner->viewport()->height() != renderedHeight)
        {
            if (!layoutQueued)
            {
                layoutQueued = true;
                QTimer::singleShot(0, owner, [this]()
                {
                    layoutQueued = false;
                    layout(false);
                });
            }
        }
    }

    void buildFindIndex()
    {
        findLeaves.clear();
        findBuffer.clear();
        if (document)
        {
            collectHtmlText(document->root(), findBuffer, &findLeaves);
        }
        findIndexValid = true;
    }

    void recomputeFindRects()
    {
        findRects.clear();
        for (const QPair<int, int>& range : findRanges)
        {
            const int rangeStart = range.first;
            const int rangeEnd = rangeStart + range.second;
            QList<QRectF> rects;
            for (const HtmlFindLeaf& leaf : findLeaves)
            {
                const int leafStart = leaf.start;
                const int leafEnd = leafStart + static_cast<int>(leaf.text.size());
                if (rangeEnd <= leafStart || rangeStart >= leafEnd)
                {
                    continue;
                }
                const litehtml::position placement = leaf.element->get_placement();
                if (placement.width.value() <= 0.0f || placement.height.value() <= 0.0f)
                {
                    continue;
                }
                const int localStart = std::max(0, rangeStart - leafStart);
                const int localEnd = std::min(static_cast<int>(leaf.text.size()), rangeEnd - leafStart);
                if (localEnd <= localStart)
                {
                    continue;
                }
                const QFont* font = reinterpret_cast<const QFont*>(leaf.element->css().get_font());
                const QFontMetricsF metrics { font ? *font : container.defaultFont() };
                const qreal x = static_cast<float>(placement.x) + metrics.horizontalAdvance(leaf.text.left(localStart));
                const qreal width = metrics.horizontalAdvance(leaf.text.mid(localStart, localEnd - localStart));
                rects.append(QRectF { x, static_cast<float>(placement.y), std::max<qreal>(width, 1.0),
                                      static_cast<float>(placement.height) });
            }
            findRects.append(rects);
        }
    }

    void paintFindHighlights(QPainter* painter) const
    {
        if (findRects.isEmpty())
        {
            return;
        }
        const qreal zoom = zoomFactor();
        const qreal scrollX = owner->horizontalScrollBar()->value() / zoom;
        const qreal scrollY = owner->verticalScrollBar()->value() / zoom;
        const QColor baseColor = owner->palette().color(QPalette::Highlight);
        for (int i = 0; i < findRects.size(); ++i)
        {
            QColor color = baseColor;
            color.setAlpha(i == currentFindMatch ? 140 : 70);
            painter->setPen(Qt::NoPen);
            painter->setBrush(color);
            for (const QRectF& rect : findRects.at(i))
            {
                painter->fillRect(rect.translated(-scrollX, -scrollY), color);
            }
        }
    }

    void rebuild()
    {
        container.clearImages();
        title.clear();
        findLeaves.clear();
        findBuffer.clear();
        findRanges.clear();
        findRects.clear();
        findIndexValid = false;
        currentFindMatch = -1;
        document.reset();
        renderedWidth = -1;
        renderedHeight = -1;
        renderedZoomPercent = zoomPercent;
        if (html.trimmed().isEmpty())
        {
            updateScrollBars();
            owner->viewport()->update();
            return;
        }
        const std::string source = html.toUtf8().toStdString();
        const std::string userCss = styleSheet.toUtf8().toStdString();
        updateViewport();
        document = litehtml::document::createFromString(source, &container, litehtml::master_css, userCss);
        layout(true);
    }

    SuHtmlView* owner;
    SuHtmlContainer container;
    litehtml::document::ptr document;
    QString html;
    QString styleSheet;
    QString title;
    QUrl baseUrl;
    int renderedWidth { -1 };
    int renderedHeight { -1 };
    bool inLayout { false };
    bool layoutQueued { false };

    QList<HtmlFindLeaf> findLeaves;
    QString findBuffer;
    QList<QPair<int, int>> findRanges;
    QList<QList<QRectF>> findRects;
    int currentFindMatch { -1 };
    bool findIndexValid { false };
    qreal wheelOffset { 0.0 };
    bool ctrlImageClick { false };
    int clickCount { 0 };
    QElapsedTimer clickTimer;
    QPointF lastClickPosition;
    int zoomPercent { 100 };
    int renderedZoomPercent { 100 };
    QAction* copyAction { nullptr };
    QAction* selectAllAction { nullptr };
    QAction* findAction { nullptr };
    QAction* zoomInAction { nullptr };
    QAction* zoomOutAction { nullptr };
    QAction* zoomResetAction { nullptr };

    /// Counts consecutive left-button presses at the same spot, so a triple click can be told
    /// from the double click Qt reports on the second press and the plain press it reports on
    /// the third.
    int registerClick(const QPointF& position)
    {
        const qreal limit = QApplication::startDragDistance();
        const qreal dx = position.x() - lastClickPosition.x();
        const qreal dy = position.y() - lastClickPosition.y();
        const bool near = dx * dx + dy * dy <= limit * limit;
        if (clickCount > 0 && clickTimer.isValid() &&
            clickTimer.elapsed() <= QApplication::doubleClickInterval() && near)
        {
            ++clickCount;
        }
        else
        {
            clickCount = 1;
        }
        clickTimer.restart();
        lastClickPosition = position;
        return clickCount;
    }

    void resetClicks()
    {
        clickCount = 0;
        clickTimer.invalidate();
    }
};

SuHtmlView::SuHtmlView(QWidget* parent) :
    QAbstractScrollArea { parent }, impl { new SuHtmlViewPrivate { this } }
{
    setFrameShape(QFrame::NoFrame);
    setFocusPolicy(Qt::StrongFocus);
    setMouseTracking(true);
    viewport()->setMouseTracking(true);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    verticalScrollBar()->setSingleStep(kScrollStep);

    impl->copyAction = new QAction { tr("Copy"), this };
    impl->copyAction->setObjectName(QStringLiteral("htmlViewCopyAction"));
    impl->copyAction->setShortcut(QKeySequence::Copy);
    impl->copyAction->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    QObject::connect(impl->copyAction, &QAction::triggered, this, [this]()
    {
        const QString text = selectedText();
        if (!text.isEmpty())
        {
            QApplication::clipboard()->setText(text);
        }
    });
    addAction(impl->copyAction);

    impl->selectAllAction = new QAction { tr("Select All"), this };
    impl->selectAllAction->setObjectName(QStringLiteral("htmlViewSelectAllAction"));
    impl->selectAllAction->setShortcut(QKeySequence::SelectAll);
    impl->selectAllAction->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    QObject::connect(impl->selectAllAction, &QAction::triggered, this, &SuHtmlView::selectAll);
    addAction(impl->selectAllAction);

    impl->findAction = new QAction { tr("Find..."), this };
    impl->findAction->setObjectName(QStringLiteral("htmlViewFindAction"));
    impl->findAction->setShortcut(QKeySequence::Find);
    impl->findAction->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    QObject::connect(impl->findAction, &QAction::triggered, this, [this]()
    {
        emit findRequested();
    });
    addAction(impl->findAction);

    impl->zoomInAction = new QAction { tr("Zoom &In"), this };
    impl->zoomInAction->setObjectName(QStringLiteral("htmlViewZoomInAction"));
    impl->zoomInAction->setShortcuts({ QKeySequence { Qt::CTRL | Qt::Key_Plus },
                                       QKeySequence { Qt::CTRL | Qt::Key_Equal } });
    impl->zoomInAction->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    QObject::connect(impl->zoomInAction, &QAction::triggered, this, &SuHtmlView::zoomIn);
    addAction(impl->zoomInAction);

    impl->zoomOutAction = new QAction { tr("Zoom &Out"), this };
    impl->zoomOutAction->setObjectName(QStringLiteral("htmlViewZoomOutAction"));
    impl->zoomOutAction->setShortcut(QKeySequence { Qt::CTRL | Qt::Key_Minus });
    impl->zoomOutAction->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    QObject::connect(impl->zoomOutAction, &QAction::triggered, this, &SuHtmlView::zoomOut);
    addAction(impl->zoomOutAction);

    impl->zoomResetAction = new QAction { tr("&Reset Zoom"), this };
    impl->zoomResetAction->setObjectName(QStringLiteral("htmlViewZoomResetAction"));
    impl->zoomResetAction->setShortcut(QKeySequence { Qt::CTRL | Qt::Key_0 });
    impl->zoomResetAction->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    QObject::connect(impl->zoomResetAction, &QAction::triggered, this, &SuHtmlView::resetZoom);
    addAction(impl->zoomResetAction);

    impl->container.setDefaultFont(font());

    impl->container.setLinkClickedCallback([this](const QUrl& url)
    {
        QMetaObject::invokeMethod(this, [this, url]()
        {
            emit linkClicked(url);
        }, Qt::QueuedConnection);
    });
    impl->container.setImageClickedCallback([this](const QUrl& url)
    {
        QMetaObject::invokeMethod(this, [this, url]()
        {
            emit imageClicked(url);
        }, Qt::QueuedConnection);
    });
    impl->container.setCursorCallback([this](Qt::CursorShape shape)
    {
        viewport()->setCursor(QCursor { shape });
    });
    impl->container.setCaptionCallback([this](const QString& title)
    {
        if (impl->title == title)
        {
            return;
        }
        impl->title = title;
        emit titleChanged(title);
    });
    impl->container.setRepaintCallback([this](const QRect& documentRect)
    {
        const qreal zoom = impl->zoomFactor();
        QRect rect { qRound(documentRect.x() * zoom), qRound(documentRect.y() * zoom),
                     qRound(documentRect.width() * zoom), qRound(documentRect.height() * zoom) };
        rect.translate(-horizontalScrollBar()->value(), -verticalScrollBar()->value());
        viewport()->update(rect);
    });

    connect(verticalScrollBar(), &QScrollBar::valueChanged, this, [this]()
    {
        impl->updateViewport();
        viewport()->update();
    });
}

SuHtmlView::~SuHtmlView()
{
    delete impl;
}

void SuHtmlView::setHtml(const QString& html)
{
    if (impl->html == html && impl->document)
    {
        return;
    }
    impl->html = html;
    verticalScrollBar()->setValue(0);
    impl->rebuild();
}

QString SuHtmlView::html() const
{
    return impl->html;
}

void SuHtmlView::setBaseUrl(const QUrl& url)
{
    if (impl->baseUrl == url)
    {
        return;
    }
    impl->baseUrl = url;
    impl->container.setBaseUrl(url);
    if (impl->document)
    {
        impl->rebuild();
    }
}

QUrl SuHtmlView::baseUrl() const
{
    return impl->baseUrl;
}

void SuHtmlView::setDocumentStyleSheet(const QString& css)
{
    if (impl->styleSheet == css)
    {
        return;
    }
    impl->styleSheet = css;
    if (impl->document)
    {
        impl->rebuild();
    }
}

QString SuHtmlView::documentStyleSheet() const
{
    return impl->styleSheet;
}

void SuHtmlView::setDefaultFont(const QFont& font)
{
    impl->container.setDefaultFont(font);
    if (impl->document)
    {
        impl->rebuild();
    }
}

QFont SuHtmlView::defaultFont() const
{
    return impl->container.defaultFont();
}

bool SuHtmlView::scrollToAnchor(const QString& anchor)
{
    if (!impl->document)
    {
        return false;
    }
    QString name = anchor;
    if (name.startsWith(QLatin1Char('#')))
    {
        name.remove(0, 1);
    }
    if (name.isEmpty())
    {
        return false;
    }
    litehtml::element::ptr element = findElementByAnchor(impl->document->root(), name);
    if (!element)
    {
        const QString decoded = QUrl::fromPercentEncoding(name.toUtf8());
        if (decoded != name)
        {
            element = findElementByAnchor(impl->document->root(), decoded);
        }
    }
    if (!element)
    {
        return false;
    }
    element->ensure_visible();
    const litehtml::position placement = element->get_placement();
    verticalScrollBar()->setValue(
        std::max(0, static_cast<int>(std::lround(static_cast<float>(placement.y) * impl->zoomFactor()))));
    return true;
}

QString SuHtmlView::title() const
{
    return impl->title;
}

int SuHtmlView::zoomPercent() const
{
    return impl->zoomPercent;
}

void SuHtmlView::setZoomPercent(int percent)
{
    const int next = qBound(kMinZoomPercent, percent, kMaxZoomPercent);
    if (next == impl->zoomPercent)
    {
        return;
    }

    // Keep the same document position at the top of the viewport. The scrollbar itself is in
    // device pixels while litehtml lays out in CSS pixels, so convert through the old factor.
    const qreal oldZoom = impl->zoomFactor();
    const qreal documentTop = verticalScrollBar()->value() / oldZoom;
    impl->zoomPercent = next;
    impl->layout(true);
    verticalScrollBar()->setValue(qRound(documentTop * impl->zoomFactor()));
    viewport()->update();
}

void SuHtmlView::zoomIn()
{
    setZoomPercent(impl->zoomPercent + kZoomStepPercent);
}

void SuHtmlView::zoomOut()
{
    setZoomPercent(impl->zoomPercent - kZoomStepPercent);
}

void SuHtmlView::resetZoom()
{
    setZoomPercent(100);
}

void SuHtmlView::selectAll()
{
    if (!impl->document)
    {
        return;
    }
    impl->document->select_all_text([this](const litehtml::position& box)
    {
        impl->repaintDocumentRect(box);
    });
    viewport()->update();
}

void SuHtmlView::clearSelection()
{
    if (!impl->document)
    {
        return;
    }
    impl->document->clear_selection([this](const litehtml::position& box)
    {
        impl->repaintDocumentRect(box);
    });
    viewport()->update();
}

QString SuHtmlView::selectedText() const
{
    if (!impl->document)
    {
        return {};
    }
    return QString::fromStdString(impl->document->get_selection());
}

QString SuHtmlView::plainText() const
{
    if (!impl->document)
    {
        return {};
    }
    QString buffer;
    collectHtmlText(impl->document->root(), buffer, nullptr);
    return buffer;
}

int SuHtmlView::findMatches(const QRegularExpression& expression, bool wholeWords, int maxMatches)
{
    impl->findRanges.clear();
    impl->findRects.clear();
    impl->currentFindMatch = -1;
    if (!impl->document || !expression.isValid() || expression.pattern().isEmpty())
    {
        viewport()->update();
        return 0;
    }
    if (!impl->findIndexValid)
    {
        impl->buildFindIndex();
    }
    if (maxMatches <= 0)
    {
        maxMatches = 20000;
    }
    QRegularExpressionMatchIterator iterator = expression.globalMatch(impl->findBuffer);
    while (iterator.hasNext() && impl->findRanges.size() < maxMatches)
    {
        const QRegularExpressionMatch match = iterator.next();
        const int start = static_cast<int>(match.capturedStart());
        const int length = static_cast<int>(match.capturedLength());
        if (length <= 0)
        {
            continue;
        }
        if (wholeWords && !isWholeWordFind(impl->findBuffer, start, length))
        {
            continue;
        }
        impl->findRanges.append(qMakePair(start, length));
    }
    impl->recomputeFindRects();
    viewport()->update();
    return impl->findRanges.size();
}

int SuHtmlView::findMatchCount() const
{
    return static_cast<int>(impl->findRanges.size());
}

int SuHtmlView::currentFindMatch() const
{
    return impl->currentFindMatch;
}

bool SuHtmlView::setCurrentFindMatch(int index)
{
    if (!impl->document || index < 0 || index >= impl->findRanges.size())
    {
        return false;
    }
    impl->currentFindMatch = index;
    if (impl->findRects.isEmpty())
    {
        impl->recomputeFindRects();
    }
    QRectF target;
    if (index < impl->findRects.size() && !impl->findRects.at(index).isEmpty())
    {
        target = impl->findRects.at(index).first();
    }
    if (target.isValid())
    {
        QScrollBar* bar = verticalScrollBar();
        constexpr int margin = 16;
        const qreal zoom = impl->zoomFactor();
        const int top = static_cast<int>(std::floor(target.top() * zoom));
        const int bottom = static_cast<int>(std::ceil(target.bottom() * zoom));
        if (top < bar->value() + margin)
        {
            bar->setValue(std::max(bar->minimum(), top - margin));
        }
        else if (bottom > bar->value() + viewport()->height() - margin)
        {
            bar->setValue(std::min(bar->maximum(), bottom - viewport()->height() + margin));
        }
    }
    viewport()->update();
    return true;
}

void SuHtmlView::clearFindMatches()
{
    impl->findRanges.clear();
    impl->findRects.clear();
    impl->currentFindMatch = -1;
    viewport()->update();
}

void SuHtmlView::paintEvent(QPaintEvent* event)
{
    QPainter painter { viewport() };
    painter.fillRect(event->rect(), palette().base());
    if (!impl->document)
    {
        return;
    }
    if (impl->renderedWidth < 0)
    {
        impl->layout(true);
    }
    impl->updateViewport();
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::TextAntialiasing, true);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
    const qreal zoom = impl->zoomFactor();
    const int scrollX = horizontalScrollBar()->value();
    const int scrollY = verticalScrollBar()->value();
    const qreal cssScrollX = scrollX / zoom;
    const qreal cssScrollY = scrollY / zoom;
    const litehtml::position clip { static_cast<float>(event->rect().x() / zoom),
                                    static_cast<float>(event->rect().y() / zoom),
                                    static_cast<float>(event->rect().width() / zoom),
                                    static_cast<float>(event->rect().height() / zoom) };
    painter.scale(zoom, zoom);
    impl->document->draw(reinterpret_cast<litehtml::uint_ptr>(&painter), static_cast<float>(-cssScrollX),
                         static_cast<float>(-cssScrollY), &clip);
    impl->paintFindHighlights(&painter);
}

void SuHtmlView::resizeEvent(QResizeEvent* event)
{
    QAbstractScrollArea::resizeEvent(event);
    impl->layout(false);
}

void SuHtmlView::mousePressEvent(QMouseEvent* event)
{
    if (!impl->document || event->button() != Qt::LeftButton)
    {
        impl->resetClicks();
        QAbstractScrollArea::mousePressEvent(event);
        return;
    }
    if (event->modifiers().testFlag(Qt::ControlModifier) && !impl->imageUrlAt(event->position()).isEmpty())
    {
        impl->ctrlImageClick = true;
        impl->resetClicks();
        setFocus(Qt::MouseFocusReason);
        event->accept();
        return;
    }
    setFocus(Qt::MouseFocusReason);
    impl->updateViewport();
    const QPointF viewPosition = impl->toView(event->position());
    const QPointF documentPosition = impl->toDocument(event->position());
    const auto repaint = [this](const litehtml::position& box)
    {
        impl->repaintDocumentRect(box);
    };
    const int clicks = impl->registerClick(event->position());
    impl->document->on_lbutton_down(static_cast<float>(documentPosition.x()), static_cast<float>(documentPosition.y()),
                                    static_cast<float>(viewPosition.x()), static_cast<float>(viewPosition.y()),
                                    modifierMask(event->modifiers()), repaint);
    if (clicks >= 3)
    {
        // Qt reports the third press as a plain press, which would otherwise clear the word the
        // double click selected. A conventional triple click selects the whole line instead.
        impl->document->select_line_at(static_cast<float>(documentPosition.x()),
                                       static_cast<float>(documentPosition.y()),
                                       static_cast<float>(viewPosition.x()), static_cast<float>(viewPosition.y()),
                                       repaint);
    }
    else if (clicks == 2)
    {
        // A platform (or a test) that delivers the second click as a press still gets word
        // selection, which Qt's double-click event normally requests.
        impl->document->on_lbutton_double_click(
            static_cast<float>(documentPosition.x()), static_cast<float>(documentPosition.y()),
            static_cast<float>(viewPosition.x()), static_cast<float>(viewPosition.y()),
            modifierMask(event->modifiers()), repaint);
    }
    event->accept();
}

void SuHtmlView::mouseMoveEvent(QMouseEvent* event)
{
    if (!impl->document)
    {
        QAbstractScrollArea::mouseMoveEvent(event);
        return;
    }
    impl->updateViewport();
    const QPointF viewPosition = impl->toView(event->position());
    const QPointF documentPosition = impl->toDocument(event->position());
    impl->document->on_mouse_over(static_cast<float>(documentPosition.x()), static_cast<float>(documentPosition.y()),
                                  static_cast<float>(viewPosition.x()), static_cast<float>(viewPosition.y()),
                                  modifierMask(event->modifiers()), [this](const litehtml::position& box)
    {
        impl->repaintDocumentRect(box);
    });
    event->accept();
}

void SuHtmlView::mouseReleaseEvent(QMouseEvent* event)
{
    if (impl->ctrlImageClick)
    {
        impl->ctrlImageClick = false;
        if (event->button() == Qt::LeftButton)
        {
            const QUrl imageUrl = impl->imageUrlAt(event->position());
            if (!imageUrl.isEmpty())
            {
                emit imageClicked(imageUrl);
            }
            event->accept();
            return;
        }
    }
    if (!impl->document || event->button() != Qt::LeftButton)
    {
        QAbstractScrollArea::mouseReleaseEvent(event);
        return;
    }
    impl->updateViewport();
    const QPointF viewPosition = impl->toView(event->position());
    const QPointF documentPosition = impl->toDocument(event->position());
    impl->document->on_lbutton_up(static_cast<float>(documentPosition.x()), static_cast<float>(documentPosition.y()),
                                  static_cast<float>(viewPosition.x()), static_cast<float>(viewPosition.y()),
                                  modifierMask(event->modifiers()), [this](const litehtml::position& box)
    {
        impl->repaintDocumentRect(box);
    });
    event->accept();
}

void SuHtmlView::mouseDoubleClickEvent(QMouseEvent* event)
{
    if (!impl->document || event->button() != Qt::LeftButton)
    {
        impl->resetClicks();
        QAbstractScrollArea::mouseDoubleClickEvent(event);
        return;
    }
    impl->updateViewport();
    const QPointF viewPosition = impl->toView(event->position());
    const QPointF documentPosition = impl->toDocument(event->position());
    const auto repaint = [this](const litehtml::position& box)
    {
        impl->repaintDocumentRect(box);
    };
    const int clicks = impl->registerClick(event->position());
    impl->document->on_lbutton_double_click(static_cast<float>(documentPosition.x()),
                                            static_cast<float>(documentPosition.y()),
                                            static_cast<float>(viewPosition.x()), static_cast<float>(viewPosition.y()),
                                            modifierMask(event->modifiers()), repaint);
    if (clicks >= 3)
    {
        // Some platforms deliver the third click as another double-click event.
        impl->document->select_line_at(static_cast<float>(documentPosition.x()),
                                       static_cast<float>(documentPosition.y()),
                                       static_cast<float>(viewPosition.x()), static_cast<float>(viewPosition.y()),
                                       repaint);
    }
    event->accept();
}

void SuHtmlView::leaveEvent(QEvent* event)
{
    QAbstractScrollArea::leaveEvent(event);
    if (impl->document)
    {
        impl->document->on_mouse_leave([this](const litehtml::position& box)
        {
            impl->repaintDocumentRect(box);
        });
    }
    viewport()->unsetCursor();
}

void SuHtmlView::wheelEvent(QWheelEvent* event)
{
    if (event->modifiers().testFlag(Qt::ControlModifier))
    {
        int delta = event->angleDelta().y();
        if (delta == 0)
        {
            delta = event->pixelDelta().y();
        }
        if (delta != 0)
        {
            if (delta > 0)
            {
                zoomIn();
            }
            else
            {
                zoomOut();
            }
            event->accept();
            return;
        }
    }

    QScrollBar* bar = verticalScrollBar();
    const int angleX = event->angleDelta().x();
    const int angleY = event->angleDelta().y();
    const bool shift = event->modifiers().testFlag(Qt::ShiftModifier);
    const int lines = QApplication::wheelScrollLines();
    const qreal stepPixels = lines > 0 ? static_cast<qreal>(lines) * bar->singleStep() : bar->pageStep();
    const qreal wheelX = static_cast<qreal>(angleX) / 120.0 * stepPixels;
    const qreal wheelY = static_cast<qreal>(angleY) / 120.0 * stepPixels;

    qreal innerDx = 0.0;
    qreal innerDy = 0.0;
    if (shift && angleX == 0)
    {
        // Shift+wheel is the browser's horizontal scroll gesture.
        innerDx = -wheelY;
    }
    else if (angleX != 0 || angleY != 0)
    {
        innerDx = wheelX;
        innerDy = -wheelY;
    }
    else if (!event->pixelDelta().isNull())
    {
        const QPoint pixel = event->pixelDelta();
        innerDx = shift ? -static_cast<qreal>(pixel.y()) : static_cast<qreal>(pixel.x());
        innerDy = shift ? 0.0 : -static_cast<qreal>(pixel.y());
    }

    if (impl->document && (innerDx != 0.0 || innerDy != 0.0))
    {
        const QPointF viewPosition = impl->toView(event->position());
        const QPointF documentPosition = impl->toDocument(event->position());
        const qreal zoom = impl->zoomFactor();
        const std::vector<litehtml::scroll_values> scrolled = impl->document->on_scroll(
            static_cast<float>(innerDx / zoom), static_cast<float>(innerDy / zoom),
            static_cast<float>(documentPosition.x()), static_cast<float>(documentPosition.y()),
            static_cast<float>(viewPosition.x()), static_cast<float>(viewPosition.y()));
        if (!scrolled.empty())
        {
            if (!impl->findRanges.isEmpty())
            {
                impl->recomputeFindRects();
            }
            viewport()->update();
            event->accept();
            return;
        }
    }

    if (angleY != 0)
    {
        // Follow QScrollBar's rule: a 120-unit detent scrolls wheelScrollLines() * singleStep
        // pixels. Fractional detents (high-resolution wheels send 15/30/60) accumulate until a
        // whole pixel is available. pixelDelta() is ignored while angleDelta() exists: X11
        // smooth-scroll devices report a small pixel delta next to the much larger angle delta,
        // and using pixels alone made one notch scroll only a fraction of the expected distance.
        if (lines <= 0)
        {
            impl->wheelOffset = 0;
            bar->setValue(bar->value() - (angleY > 0 ? 1 : -1) * bar->pageStep());
        }
        else
        {
            if ((angleY > 0 && impl->wheelOffset < 0) || (angleY < 0 && impl->wheelOffset > 0))
            {
                impl->wheelOffset = 0;
            }
            impl->wheelOffset += static_cast<qreal>(angleY) / 120.0 * lines * bar->singleStep();
            const int delta = static_cast<int>(impl->wheelOffset);
            impl->wheelOffset -= delta;
            if (delta != 0)
            {
                bar->setValue(bar->value() - delta);
            }
        }
        event->accept();
        return;
    }
    if (!event->pixelDelta().isNull())
    {
        const int delta = event->pixelDelta().y();
        if (delta != 0)
        {
            bar->setValue(bar->value() - delta);
        }
        event->accept();
        return;
    }
    QAbstractScrollArea::wheelEvent(event);
}

void SuHtmlView::keyPressEvent(QKeyEvent* event)
{
    if (event->matches(QKeySequence::Copy))
    {
        impl->copyAction->trigger();
        event->accept();
        return;
    }
    if (event->matches(QKeySequence::SelectAll))
    {
        impl->selectAllAction->trigger();
        event->accept();
        return;
    }
    if (event->matches(QKeySequence::Find))
    {
        impl->findAction->trigger();
        event->accept();
        return;
    }
    if (actionMatchesKey(impl->zoomInAction, event))
    {
        impl->zoomInAction->trigger();
        event->accept();
        return;
    }
    if (actionMatchesKey(impl->zoomOutAction, event))
    {
        impl->zoomOutAction->trigger();
        event->accept();
        return;
    }
    if (actionMatchesKey(impl->zoomResetAction, event))
    {
        impl->zoomResetAction->trigger();
        event->accept();
        return;
    }
    if (event->key() == Qt::Key_Escape)
    {
        clearSelection();
        event->accept();
        return;
    }

    QScrollBar* bar = verticalScrollBar();
    const int page = bar->pageStep();
    const int step = bar->singleStep();
    bool handled = true;
    switch (event->key())
    {
    case Qt::Key_Up:
        bar->setValue(bar->value() - step);
        break;
    case Qt::Key_Down:
        bar->setValue(bar->value() + step);
        break;
    case Qt::Key_PageUp:
        bar->setValue(bar->value() - page);
        break;
    case Qt::Key_PageDown:
    case Qt::Key_Space:
        bar->setValue(bar->value() + page);
        break;
    case Qt::Key_Home:
        bar->setValue(bar->minimum());
        break;
    case Qt::Key_End:
        bar->setValue(bar->maximum());
        break;
    default:
        handled = false;
        break;
    }
    if (handled)
    {
        event->accept();
        return;
    }
    QAbstractScrollArea::keyPressEvent(event);
}

void SuHtmlView::contextMenuEvent(QContextMenuEvent* event)
{
    QMenu menu { this };
    menu.setObjectName(QStringLiteral("htmlViewContextMenu"));
    impl->copyAction->setEnabled(!selectedText().isEmpty());
    menu.addAction(impl->copyAction);
    menu.addAction(impl->selectAllAction);
    menu.addSeparator();
    menu.addAction(impl->findAction);
    menu.addSeparator();
    menu.addAction(impl->zoomInAction);
    menu.addAction(impl->zoomOutAction);
    menu.addAction(impl->zoomResetAction);
    menu.exec(event->globalPos());
    // The copy action must stay usable for a later Ctrl+C even after a menu was opened with an
    // empty selection.
    impl->copyAction->setEnabled(true);
    event->accept();
}

bool SuHtmlView::event(QEvent* event)
{
    if (event->type() == QEvent::ShortcutOverride)
    {
        auto* key = static_cast<QKeyEvent*>(event);
        if (key->matches(QKeySequence::Copy) || key->matches(QKeySequence::SelectAll) ||
            key->matches(QKeySequence::Find) || actionMatchesKey(impl->zoomInAction, key) ||
            actionMatchesKey(impl->zoomOutAction, key) || actionMatchesKey(impl->zoomResetAction, key))
        {
            // The window-level Edit actions also own these shortcuts. Claim them while the
            // preview has focus so Ctrl+C/Ctrl+A act on the rendered document, not the source
            // editor behind it, Ctrl+F opens the preview Find strip, and the preview keeps its
            // own zoom independent of the editor.
            event->accept();
            return true;
        }
    }
    return QAbstractScrollArea::event(event);
}

void SuHtmlView::changeEvent(QEvent* event)
{
    if (event->type() == QEvent::LanguageChange)
    {
        impl->copyAction->setText(tr("Copy"));
        impl->selectAllAction->setText(tr("Select All"));
        impl->findAction->setText(tr("Find..."));
        impl->zoomInAction->setText(tr("Zoom &In"));
        impl->zoomOutAction->setText(tr("Zoom &Out"));
        impl->zoomResetAction->setText(tr("&Reset Zoom"));
    }
    QAbstractScrollArea::changeEvent(event);
}
