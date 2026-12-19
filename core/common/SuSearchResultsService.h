// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"
#include "SuSearchTypes.h"
#include "SuService.h"

#include <QList>
#include <QObject>
#include <QString>

#include <functional>

QT_BEGIN_NAMESPACE

class QcwWindow;
class QWidget;

/// The identity of one streaming search session; 0 means "no session".
using SuSearchSession = quint64;

/**
 * The cancellation callback a streaming producer registers with beginSearch().
 *
 * @details The service calls it on the GUI thread when the user presses Cancel in the panel or
 * when the session must give way (the panel is replaced, the view is destroyed, the service
 * stops). It must be fast and must not call back into SuSearchResultsService; the producer
 * stops its engine and later reports the end through endSearch().
 */
using SuSearchCancelHandler = std::function<void()>;

/**
 * @struct SuSearchSessionState
 * @brief Everything the Search Results panel needs to render one window's shown result.
 *
 * @details The service, not the view, owns the shown search: a window has at most one session
 * (a one-shot snapshot or a running stream), and sessionState() hands out a copy of it. A
 * consumer re-reads this after searchResultsShown()/searchingStarted() and applies it as a
 * whole, so a new search replaces every previous row instead of merging into it.
 *
 * @c session is 0 when the window has no shown result. A completed snapshot also has a session
 * id (producers never see it) so a consumer can correlate the state with the signal that
 * announced it; @c end is its final status. @c searching is true between searchingStarted()
 * and searchingEnded(); @c cancelling is true after the user asked the producer to stop.
 */
struct SuSearchSessionState
{
    SuSearchSession session { 0 };
    QString title;
    SuSearchOptions options;
    QList<SuSearchMatch> matches;
    bool searching { false };
    bool cancelling { false };
    SuSearchEnd end;
};

/**
 * @brief The key the search service scopes a session by.
 *
 * @details Normally the window id. A window without an id (tests, unusual embedders) still gets
 * a stable per-window key derived from its address, so two id-less windows never share a
 * session. The view and the implementation must both use this function.
 */
GUSU_EXPORT QString suSearchWindowId(const QcwWindow* window);

/**
 * @class SuSearchResultsService
 * @brief The contract a producer uses to show a search result in the requesting window.
 *
 * @details Find References and Find in Files produce search results and hand them to this
 * service; the editor never knows which plugin owns the panel, and a deployment without the
 * search results view only loses the panel, not the request.
 *
 * The service is a QObject because it owns the shown session state and notifies its consumers:
 * a producer calls the imperative half, and the panel is a consumer that subscribes to the
 * signals, pulls sessionState() for a new session and applies later batches incrementally. The
 * implementation derives this class (and therefore QObject and SuService) and registers it in
 * the typed service table under this contract type (`SuServices::add<SuSearchResultsService>()`).
 *
 * Two modes share one surface:
 * - a snapshot: showSearchResults() replaces the window's panel content in one call (Find References);
 * - a stream: beginSearch() opens a session, appendSearchMatches() adds batches and
 *   endSearch() finishes it (Find in Files). A second beginSearch() or a snapshot call
 *   for the same window cancels the previous session first.
 *
 * Ownership: the service owns the session state (title, rewrite options, matches, searching/
 * cancelling flags, final status) per window. The view owns only its rendering/model. The
 * implementation still keeps a QPointer to the window's view so it can reveal the panel and
 * notice when the user closes it; it never calls a method on the concrete view type.
 *
 * Scope: the service is process/workspace level, the shown content belongs to the window that
 * owns @p origin. All methods and signals run on the GUI thread. There is no revision, merge or
 * automatic refresh: a session's appends are applied in order, and a result is a snapshot.
 */
class GUSU_EXPORT SuSearchResultsService : public QObject, public SuService
{
    Q_OBJECT
public:
    explicit SuSearchResultsService(QObject* parent = nullptr);
    ~SuSearchResultsService() override;

    /// Replaces the result shown in @p origin's window and brings the panel forward.
    virtual void showSearchResults(QWidget* origin, const SuSearchResult& result) = 0;

    /**
     * @brief Opens a streaming session in @p origin's window.
     * @param title The translated base title, for example "Find in Files: TODO".
     * @param options The rewrite row the panel shows (None for a plain search) and the
     *                language/mode hints that travel with it.
     * @param cancel Called when the user cancels or the session has to give way; may be empty.
     * @return The session id, or 0 when the panel cannot be shown (the producer must not start).
     * @details Cancels the window's previous session first. The panel is cleared and shows the
     * searching state before this returns.
     */
    virtual SuSearchSession beginSearch(QWidget* origin,
                                        const QString& title,
                                        const SuSearchOptions& options,
                                        SuSearchCancelHandler cancel) = 0;

    /// Appends one batch to @p session. Ignored when the session is unknown or already ended.
    virtual void appendSearchMatches(SuSearchSession session, const QList<SuSearchMatch>& matches) = 0;

    /// Finishes @p session and leaves the panel showing its final status. Unknown sessions are ignored.
    virtual void endSearch(SuSearchSession session, const SuSearchEnd& end) = 0;

    /**
     * @brief Asks the producer of @p origin's window to cancel its active session.
     * @details The panel switches to "cancelling" and the producer's cancel handler runs once.
     * The producer still reports the end through endSearch(). No active session is a no-op.
     */
    virtual void cancelSearch(QWidget* origin) = 0;

    /**
     * @brief Forgets the result shown in @p origin's window.
     * @details A no-op while a stream is running: the producer owns the panel until it ends.
     * Emits searchCleared() so every consumer drops the rows/annotations together.
     */
    virtual void clearResults(QWidget* origin) = 0;

    /**
     * @brief The state the panel of @p windowId should show; a zero session when it is empty.
     * @details Returns a copy, matches included. Consumers call it after the reset signals
     * (searchResultsShown()/searchingStarted()) and when a view is (re)attached to the window.
     */
    virtual SuSearchSessionState sessionState(const QString& windowId) const = 0;

signals:
    /**
     * @brief A snapshot result replaced @p windowId's content.
     * @details Consumers re-read sessionState(@p windowId) and apply it as a whole; @p session
     * is the state's session id, so a slow consumer can detect a newer reset.
     */
    void searchResultsShown(const QString& windowId, SuSearchSession session);

    /**
     * @brief A streaming session opened in @p windowId, which is now in the searching state.
     * @details Consumers re-read sessionState(@p windowId) (normally with no matches yet) and
     * show the searching status. Later batches arrive through searchMatchesAppended().
     */
    void searchingStarted(const QString& windowId, SuSearchSession session);

    /// One batch of @p session arrived; consumers append it in call order.
    void searchMatchesAppended(SuSearchSession session, const QList<SuSearchMatch>& matches);

    /// The user asked @p session's producer to stop; the panel shows "cancelling".
    void searchCancelling(SuSearchSession session);

    /// @p session finished; @p end is its final status.
    void searchingEnded(SuSearchSession session, const SuSearchEnd& end);

    /// @p windowId's shown result was cleared; consumers drop every row.
    void searchCleared(const QString& windowId);
};

QT_END_NAMESPACE
