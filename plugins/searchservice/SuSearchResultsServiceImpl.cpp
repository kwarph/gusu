// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuSearchResultsServiceImpl.h"

#include "SuConsoleTypes.h"
#include "SuNamedFolders.h"
#include "SuPerspective.h"
#include "SuProblemsTypes.h"
#include "SuSearchResultsTypes.h"
#include "SuSearchWindow.h"

#include <QcwNotification.h>
#include <QcwNotificationManager.h>
#include <QcwPerspective.h>
#include <QcwPluginManager.h>
#include <QcwTabFolder.h>
#include <QcwView.h>
#include <QcwViewCreator.h>
#include <QcwWindow.h>

#include <QCoreApplication>

QT_BEGIN_NAMESPACE

namespace
{
QcwView* findView(QcwWindow* window)
{
    return window ? window->viewOfType(QString(SuSearchResultsTypes::SearchResults)) : nullptr;
}

/**
 * The folder a recovered panel is inserted into: the one the Problems view lives in, then the
 * console's, then a freshly built bottom folder, then the shared folder. Pre-created panels
 * never take this path; it exists for a window whose results tab the user closed.
 */
QcwTabFolder* placementFolder(QcwWindow* window)
{
    if (auto* perspective = qobject_cast<SuPerspective*>(window->currentPerspective()))
    {
        if (auto* folder = perspective->getFolder(SuNamedFolders::Bottom))
        {
            return folder;
        }
        if (auto* folder = perspective->folderOfViewType(SuProblemsTypes::Problems))
        {
            return folder;
        }
        if (auto* folder = perspective->folderOfViewType(SuConsoleTypes::BuildConsole))
        {
            return folder;
        }
    }

    return window->sharedFolder();
}

QString translate(const char* text)
{
    return QCoreApplication::translate("SuSearchResultsServiceImpl", text);
}

void postWarning(const QString& text)
{
    QcwNotification notification;
    notification.level = QcwNotification::Level::Warning;
    notification.title = translate("Search Results");
    notification.text = text;
    notificationManager->post(notification);
}
} // namespace

SuSearchResultsServiceImpl::SuSearchResultsServiceImpl(QObject* parent) :
    SuSearchResultsService { parent }
{
}

SuSearchResultsServiceImpl::~SuSearchResultsServiceImpl()
{
    stop();
}

QString SuSearchResultsServiceImpl::serviceName() const
{
    return QStringLiteral("SearchResults");
}

void SuSearchResultsServiceImpl::stop()
{
    // A completed snapshot has no producer to stop; an active stream must be told to give way.
    // Detach every handler first so a callback cannot observe a half-torn-down table.
    QList<SuSearchCancelHandler> handlers;
    for (auto it = mWindows.begin(); it != mWindows.end(); ++it)
    {
        if (it->current != 0 && !it->completed && it->cancel)
        {
            handlers.append(std::move(it->cancel));
            it->cancel = {};
        }
    }

    mWindows.clear();
    mWindowBySession.clear();

    for (const SuSearchCancelHandler& handler : handlers)
    {
        if (handler)
        {
            handler();
        }
    }
}

SuSearchResultsServiceImpl::Window* SuSearchResultsServiceImpl::ensureWindow(QWidget* origin, QcwWindow** windowOut)
{
    QcwWindow* window = searchWindowForOrigin(origin);
    if (!window)
    {
        qWarning() << "SuSearchResultsService: the origin widget belongs to no window";
        return nullptr;
    }
    if (windowOut)
    {
        *windowOut = window;
    }

    const QString windowId = suSearchWindowId(window);
    auto found = mWindows.find(windowId);
    if (found == mWindows.end())
    {
        Window entry;
        entry.id = windowId;
        found = mWindows.insert(windowId, entry);
    }

    QcwView* view = findView(window);
    if (!view)
    {
        auto* creator = pluginManager->getPluginT<QcwViewCreator>(QString(SuSearchResultsTypes::SearchResults));
        if (!creator)
        {
            postWarning(translate("The search results view is not available."));
            return nullptr;
        }

        view = creator->create(nullptr, true);
        if (!view)
        {
            return nullptr;
        }

        QcwTabFolder* folder = placementFolder(window);
        if (!folder || folder->addTab(view, view->windowTitle(), creator->defaultViewIcon()) < 0)
        {
            delete view;
            qWarning() << "SuSearchResultsService: no folder accepts the results panel";
            return nullptr;
        }
    }

    watchView(*found, view);
    return &*found;
}

void SuSearchResultsServiceImpl::watchView(Window& window, QcwView* view)
{
    if (window.view == view && window.viewDestroyed)
    {
        return;
    }

    if (window.viewDestroyed)
    {
        QObject::disconnect(window.viewDestroyed);
        window.viewDestroyed = {};
    }

    window.view = view;
    if (view)
    {
        const QString windowId = window.id;
        window.viewDestroyed = QObject::connect(view, &QObject::destroyed, this, [this, windowId]()
        {
            handleViewDestroyed(windowId);
        });
    }
}

void SuSearchResultsServiceImpl::handleViewDestroyed(const QString& windowId)
{
    auto found = mWindows.find(windowId);
    if (found == mWindows.end())
    {
        return;
    }

    Window& window = *found;
    window.view = nullptr;
    window.viewDestroyed = {};

    // Detach the producer before invoking it: a handler that calls back into the service must
    // find no session rather than a half-removed one.
    SuSearchCancelHandler cancel;
    if (window.current != 0 && !window.completed && window.state.searching)
    {
        cancel = std::move(window.cancel);
    }
    resetSession(window);
    mWindows.erase(found);

    if (cancel)
    {
        cancel();
    }
}

void SuSearchResultsServiceImpl::cancelActiveStream(Window& window)
{
    if (window.current == 0)
    {
        return;
    }

    // Detach the producer and drop the session mapping before invoking it: a handler that calls
    // back into the service must find no session rather than one that is being replaced.
    SuSearchCancelHandler cancel;
    if (!window.completed && window.state.searching)
    {
        cancel = std::move(window.cancel);
    }

    resetSession(window);
    if (cancel)
    {
        cancel();
    }
}

void SuSearchResultsServiceImpl::resetSession(Window& window)
{
    if (window.current != 0)
    {
        mWindowBySession.remove(window.current);
    }

    window.current = 0;
    window.state = {};
    window.cancel = {};
    window.cancelRequested = false;
    window.completed = false;
}

SuSearchResultsServiceImpl::Window* SuSearchResultsServiceImpl::windowForSession(SuSearchSession session)
{
    const auto windowId = mWindowBySession.constFind(session);
    if (windowId == mWindowBySession.constEnd())
    {
        return nullptr;
    }

    Window* window = windowForId(windowId.value());
    if (!window || window->current != session)
    {
        return nullptr;
    }
    return window;
}

SuSearchResultsServiceImpl::Window* SuSearchResultsServiceImpl::windowForId(const QString& windowId)
{
    auto found = mWindows.find(windowId);
    return found == mWindows.end() ? nullptr : &*found;
}

const SuSearchResultsServiceImpl::Window* SuSearchResultsServiceImpl::windowForId(const QString& windowId) const
{
    const auto found = mWindows.constFind(windowId);
    return found == mWindows.constEnd() ? nullptr : &*found;
}

void SuSearchResultsServiceImpl::activateView(QcwWindow* window, QcwView* view)
{
    // The reveal policy (perspective, minimized folder, tab) lives on QcwWindow, so the Build
    // console and every other related-view gesture behave the same way.
    if (window && view)
    {
        window->revealView(view);
    }
}

void SuSearchResultsServiceImpl::showSearchResults(QWidget* origin, const SuSearchResult& result)
{
    QcwWindow* window = nullptr;
    Window* entry = ensureWindow(origin, &window);
    if (!entry)
    {
        return;
    }

    // A snapshot replaces a running stream (Find References can be invoked while Find in
    // Files is running). The old producer is told to stop; its later batches are ignored.
    cancelActiveStream(*entry);

    const SuSearchSession session = mNextSession++;
    entry->current = session;
    entry->state = {};
    entry->state.session = session;
    entry->state.title = result.title;
    entry->state.options = result.options;
    entry->state.matches = result.matches;
    entry->state.searching = false;
    entry->state.cancelling = false;
    entry->completed = true;
    mWindowBySession.insert(session, entry->id);

    emit searchResultsShown(entry->id, session);
    activateView(window, entry->view);
}

SuSearchSession SuSearchResultsServiceImpl::beginSearch(QWidget* origin,
                                                        const QString& title,
                                                        const SuSearchOptions& options,
                                                        SuSearchCancelHandler cancel)
{
    QcwWindow* window = nullptr;
    Window* entry = ensureWindow(origin, &window);
    if (!entry)
    {
        return 0;
    }

    cancelActiveStream(*entry);

    const SuSearchSession session = mNextSession++;
    entry->current = session;
    entry->state = {};
    entry->state.session = session;
    entry->state.title = title;
    entry->state.options = options;
    entry->state.searching = true;
    entry->cancel = std::move(cancel);
    entry->cancelRequested = false;
    entry->completed = false;
    mWindowBySession.insert(session, entry->id);

    emit searchingStarted(entry->id, session);
    activateView(window, entry->view);
    return session;
}

void SuSearchResultsServiceImpl::appendSearchMatches(SuSearchSession session, const QList<SuSearchMatch>& matches)
{
    Window* entry = windowForSession(session);
    if (!entry || entry->completed || !entry->state.searching || matches.isEmpty())
    {
        return;
    }

    entry->state.matches.append(matches);
    emit searchMatchesAppended(session, matches);
}

void SuSearchResultsServiceImpl::endSearch(SuSearchSession session, const SuSearchEnd& end)
{
    Window* entry = windowForSession(session);
    if (!entry || entry->completed)
    {
        return;
    }

    entry->state.searching = false;
    entry->state.cancelling = false;
    entry->state.end = end;
    entry->completed = true;
    entry->cancelRequested = false;
    entry->cancel = {};

    emit searchingEnded(session, end);
}

void SuSearchResultsServiceImpl::cancelSearch(QWidget* origin)
{
    QcwWindow* window = searchWindowForOrigin(origin);
    if (!window)
    {
        return;
    }

    Window* entry = windowForId(suSearchWindowId(window));
    if (!entry || entry->current == 0 || entry->completed || entry->cancelRequested || !entry->state.searching)
    {
        return;
    }

    entry->cancelRequested = true;
    entry->state.cancelling = true;
    const SuSearchSession session = entry->current;
    emit searchCancelling(session);

    if (entry->cancel)
    {
        const SuSearchCancelHandler cancel = entry->cancel;
        cancel();
    }
    else
    {
        // No producer to report the end: finish the session on its behalf.
        endSearch(session, SuSearchEnd { SuSearchEnd::Reason::Cancelled, 0, false, {} });
    }
}

void SuSearchResultsServiceImpl::clearResults(QWidget* origin)
{
    QcwWindow* window = searchWindowForOrigin(origin);
    if (!window)
    {
        return;
    }

    const QString windowId = suSearchWindowId(window);
    Window* entry = windowForId(windowId);
    if (!entry || entry->state.searching)
    {
        return;
    }

    resetSession(*entry);
    emit searchCleared(windowId);
}

SuSearchSessionState SuSearchResultsServiceImpl::sessionState(const QString& windowId) const
{
    const Window* entry = windowForId(windowId);
    return entry ? entry->state : SuSearchSessionState {};
}

QT_END_NAMESPACE
