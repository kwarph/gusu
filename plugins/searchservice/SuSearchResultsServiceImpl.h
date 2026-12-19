// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuSearchResultsService.h"

#include <QHash>
#include <QMetaObject>
#include <QPointer>
#include <QString>

QT_BEGIN_NAMESPACE

class QcwView;
class QcwWindow;

/**
 * @class SuSearchResultsServiceImpl
 * @brief The provider behind SuSearchResultsService: owns each window's shown search session.
 *
 * @details The implementation is owned by the typed service table; the search service plugin
 * constructs it in `doRegisterContributions()`. It owns the session state (title, options,
 * matches, searching/cancelling flags, final status) keyed by the window id and broadcasts it
 * through the contract signals. The panel is a consumer: it subscribes, pulls sessionState()
 * after a reset and appends later batches. The implementation never calls a method on the
 * concrete SuSearchResultsView type; it only keeps a QPointer to the generic QcwView so it can
 * reveal the panel and notice when the user closes it.
 *
 * It stores no QcwWindow and resolves the origin window on every call. A view the user closed
 * is recreated through the view creator.
 */
class SuSearchResultsServiceImpl : public SuSearchResultsService
{
public:
    explicit SuSearchResultsServiceImpl(QObject* parent = nullptr);
    ~SuSearchResultsServiceImpl() override;

    QString serviceName() const override;
    void stop() override;

    void showSearchResults(QWidget* origin, const SuSearchResult& result) override;
    SuSearchSession beginSearch(QWidget* origin,
                                const QString& title,
                                const SuSearchOptions& options,
                                SuSearchCancelHandler cancel) override;
    void appendSearchMatches(SuSearchSession session, const QList<SuSearchMatch>& matches) override;
    void endSearch(SuSearchSession session, const SuSearchEnd& end) override;
    void cancelSearch(QWidget* origin) override;
    void clearResults(QWidget* origin) override;
    SuSearchSessionState sessionState(const QString& windowId) const override;

private:
    /// One window's panel and its current session.
    struct Window
    {
        QString id;
        QPointer<QcwView> view;
        QMetaObject::Connection viewDestroyed;
        SuSearchSession current { 0 };
        SuSearchSessionState state;
        SuSearchCancelHandler cancel;
        bool cancelRequested { false };
        bool completed { false };
    };

    /// Resolves the origin's window, finds or creates its panel, and returns its entry.
    Window* ensureWindow(QWidget* origin, QcwWindow** windowOut);

    /// Watches @p view for destruction so closing the panel stops its producer.
    void watchView(Window& window, QcwView* view);

    /// The panel was destroyed: cancel its producer and forget its session.
    void handleViewDestroyed(const QString& windowId);

    /// Drops the current session, cancelling its producer first when a stream is running.
    void cancelActiveStream(Window& window);

    /// Clears the session fields but keeps the window's view watch.
    void resetSession(Window& window);

    Window* windowForSession(SuSearchSession session);
    Window* windowForId(const QString& windowId);
    const Window* windowForId(const QString& windowId) const;

    /// Brings the panel forward through QcwWindow's reveal policy.
    static void activateView(QcwWindow* window, QcwView* view);

    QHash<QString, Window> mWindows;
    QHash<SuSearchSession, QString> mWindowBySession;
    SuSearchSession mNextSession { 1 };
};

QT_END_NAMESPACE
