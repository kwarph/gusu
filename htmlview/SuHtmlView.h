// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuHtmlViewGlobal.h"

#include <QAbstractScrollArea>
#include <QFont>
#include <QRegularExpression>
#include <QUrl>

QT_BEGIN_NAMESPACE

class QContextMenuEvent;
class QEvent;
class QKeyEvent;
class QMouseEvent;
class QPaintEvent;
class QResizeEvent;
class QWheelEvent;
class SuHtmlViewPrivate;

/**
 * @class SuHtmlView
 * @brief A reusable read-only HTML/CSS view backed by litehtml and QPainter.
 *
 * @details The view owns a litehtml document and paints it into a QAbstractScrollArea viewport.
 * HTML parsing, CSS cascade, layout and text selection are implemented by litehtml; the Qt side
 * supplies the paint backend, scrolling, mouse/keyboard forwarding, clipboard copy and local
 * image loading. It renders static HTML only: there is no JavaScript, form editing or network
 * resource loading.
 *
 * `setHtml()` accepts a full document or a fragment. Text selection, Ctrl+C, Ctrl+A, Ctrl+F,
 * Ctrl++/Ctrl+-/Ctrl+0, the context menu and per-view zoom work out of the box; links are
 * reported through linkClicked(). The zoom is independent of any host editor. The caller owns
 * link policy (open a file, follow an external URL, or keep the current page) and the preview
 * Find action (findRequested()).
 */
class GUSUHTMLVIEW_EXPORT SuHtmlView : public QAbstractScrollArea
{
    Q_OBJECT
public:
    explicit SuHtmlView(QWidget* parent = nullptr);
    ~SuHtmlView() override;

    /// Replaces the rendered document. An empty string clears the view.
    void setHtml(const QString& html);
    QString html() const;

    /// Base URL used to resolve relative links and local images.
    void setBaseUrl(const QUrl& url);
    QUrl baseUrl() const;

    /// CSS appended after litehtml's built-in user-agent stylesheet.
    void setDocumentStyleSheet(const QString& css);
    QString documentStyleSheet() const;

    /// Default font used when the HTML/CSS does not specify one.
    void setDefaultFont(const QFont& font);
    QFont defaultFont() const;

    /// Scrolls the document to an element with the matching `id` or `name`. Returns false when
    /// the anchor does not exist.
    bool scrollToAnchor(const QString& anchor);

    /// The document title (`<title>`); empty when absent.
    QString title() const;

    /// Per-view zoom in percent (50-300, default 100), independent of the host editor's zoom.
    int zoomPercent() const;
    void setZoomPercent(int percent);
    void zoomIn();
    void zoomOut();
    void resetZoom();

    void selectAll();
    void clearSelection();
    QString selectedText() const;

    /// Plain text of the rendered document in reading order (blocks separated by newlines).
    QString plainText() const;

    /// Highlights every match of @p expression and returns the match count (capped at
    /// @p maxMatches). In-page search uses the same rendered text as plainText().
    int findMatches(const QRegularExpression& expression, bool wholeWords = false, int maxMatches = 20000);
    int findMatchCount() const;
    int currentFindMatch() const;
    /// Makes @p index the current match, scrolls it into view and repaints. Returns false when
    /// the index is out of range.
    bool setCurrentFindMatch(int index);
    void clearFindMatches();

signals:
    /// Emitted when a link is activated. The URL is resolved against the current base URL.
    void linkClicked(const QUrl& url);
    /// Emitted when an image is activated: a plain click on an image, or Ctrl+click on an image
    /// inside a link. The URL is resolved against the base URL.
    void imageClicked(const QUrl& url);
    void titleChanged(const QString& title);
    /// Emitted when the preview's Find shortcut or context-menu Find... action is used.
    void findRequested();

protected:
    bool event(QEvent* event) override;
    void changeEvent(QEvent* event) override;
    void paintEvent(QPaintEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;
    void leaveEvent(QEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void contextMenuEvent(QContextMenuEvent* event) override;

private:
    SuHtmlViewPrivate* impl;
};

QT_END_NAMESPACE
