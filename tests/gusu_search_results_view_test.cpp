// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// SuSearchResultsView as a consumer of SuSearchResultsService: the grouped panel, its
// title/count, the status line, the tab text and matchActivated navigation coordinates. A fake
// service owns the session exactly like the real provider, so the view is driven only through
// the contract signals and sessionState(), never by an imperative panel call.

#include "SuSearchResultsModel.h"
#include "SuSearchResultsService.h"
#include "SuSearchResultsView.h"
#include "SuServices.h"
#include "SuWindow.h"

#include <QcwTabFolder.h>
#include <QcwTreeProxyModel.h>
#include <QcwWindow.h>

#include <QAbstractItemModel>
#include <QAction>
#include <QApplication>
#include <QBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QTextStream>
#include <QToolBar>
#include <QToolButton>
#include <QTreeView>

#include <memory>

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

SuSearchMatch
match(const QString& path, int line, int character, const QString& lineText = {}, const QString& displayPath = {})
{
    SuSearchMatch result;
    result.path = path;
    result.range = { { line, character }, { line, character + 3 } };
    result.lineText = lineText;
    result.displayPath = displayPath;
    return result;
}

SuSearchResult result(const QString& title, const QList<SuSearchMatch>& matches)
{
    SuSearchResult value;
    value.title = title;
    value.matches = matches;
    return value;
}

/// The provider owns one window's session; this fake does the same without a plugin manager,
/// a window lookup or a view, so the panel can be tested as a pure consumer.
class FakeSearchResultsService : public SuSearchResultsService
{
public:
    QString serviceName() const override
    {
        return QStringLiteral("fake-search-results");
    }

    SuSearchSession showSnapshot(QWidget* origin, const SuSearchResult& value)
    {
        const SuSearchSession session = mNextSession++;
        mWindowId = originWindowId(origin);
        mState = {};
        mState.session = session;
        mState.title = value.title;
        mState.options = value.options;
        mState.matches = value.matches;
        mState.searching = false;
        mState.cancelling = false;
        mState.end = {};
        emit searchResultsShown(mWindowId, session);
        return session;
    }

    SuSearchSession beginStream(QWidget* origin, const QString& title, const SuSearchOptions& options)
    {
        const SuSearchSession session = mNextSession++;
        mWindowId = originWindowId(origin);
        mState = {};
        mState.session = session;
        mState.title = title;
        mState.options = options;
        mState.searching = true;
        emit searchingStarted(mWindowId, session);
        return session;
    }

    void append(SuSearchSession session, const QList<SuSearchMatch>& matches)
    {
        if (session != mState.session || !mState.searching || matches.isEmpty())
        {
            return;
        }
        mState.matches.append(matches);
        emit searchMatchesAppended(session, matches);
    }

    void finish(SuSearchSession session, const SuSearchEnd& end)
    {
        if (session != mState.session)
        {
            return;
        }
        mState.searching = false;
        mState.cancelling = false;
        mState.end = end;
        emit searchingEnded(session, end);
    }

    void showSearchResults(QWidget* origin, const SuSearchResult& value) override
    {
        showSnapshot(origin, value);
    }

    SuSearchSession
    beginSearch(QWidget* origin, const QString& title, const SuSearchOptions& options, SuSearchCancelHandler) override
    {
        return beginStream(origin, title, options);
    }

    void appendSearchMatches(SuSearchSession session, const QList<SuSearchMatch>& matches) override
    {
        append(session, matches);
    }

    void endSearch(SuSearchSession session, const SuSearchEnd& end) override
    {
        finish(session, end);
    }

    void cancelSearch(QWidget*) override
    {
        if (!mState.searching || mState.cancelling)
        {
            return;
        }
        mState.cancelling = true;
        emit searchCancelling(mState.session);
    }

    void clearResults(QWidget*) override
    {
        if (mState.searching)
        {
            return;
        }
        mState = {};
        emit searchCleared(mWindowId);
    }

    SuSearchSessionState sessionState(const QString& windowId) const override
    {
        return windowId == mWindowId ? mState : SuSearchSessionState {};
    }

    const SuSearchSessionState& state() const
    {
        return mState;
    }

private:
    static QString originWindowId(QWidget* origin)
    {
        auto* window = qobject_cast<QcwWindow*>(origin ? origin->window() : nullptr);
        return suSearchWindowId(window);
    }

    SuSearchSessionState mState;
    QString mWindowId;
    SuSearchSession mNextSession { 1 };
};
} // namespace

int main(int argc, char** argv)
{
    QApplication app { argc, argv };
    QCoreApplication::setApplicationName(QStringLiteral("gusu-search-results-view-test"));

    SuServices::resetForTesting();
    auto fakeService = std::make_unique<FakeSearchResultsService>();
    auto* service = fakeService.get();
    SuServices::add<SuSearchResultsService>(std::move(fakeService));
    QString serviceError;
    check(SuServices::startEager(&serviceError),
          QStringLiteral("the fake results service starts: %1").arg(serviceError));

    SuWindow window;
    window.setId(QStringLiteral("search-results-test"));
    window.setupUi();

    QcwTabFolder* folder = window.sharedFolder();
    check(folder != nullptr, QStringLiteral("the window has a shared folder"));
    if (!folder)
    {
        SuServices::shutdown();
        return 1;
    }

    SuSearchResultsView view;
    check(view.setupUi(new SuSearchResultsModel { &view }, new QcwTreeProxyModel { &view }),
          QStringLiteral("the view installs its model pair"));
    check(view.title().isEmpty(), QStringLiteral("the view starts without a title"));
    check(view.windowTitle() == QStringLiteral("Search Results"),
          QStringLiteral("the empty view has the default title"));
    check(view.internalView()->isHeaderHidden(), QStringLiteral("the results tree hides its header"));

    const int tab = folder->addTab(&view, view.windowTitle(), QIcon {});
    check(tab >= 0, QStringLiteral("the view lands in the tab folder"));

    QToolBar* toolbar = view.topRightToolBar();
    check(toolbar != nullptr, QStringLiteral("the view contributes a top-right toolbar"));
    auto* expandAll = view.findChild<QAction*>(QStringLiteral("expandAllAction"));
    auto* collapseAll = view.findChild<QAction*>(QStringLiteral("collapseAllAction"));
    check(toolbar && expandAll && toolbar->actions().contains(expandAll),
          QStringLiteral("the top-right toolbar carries Expand All"));
    check(toolbar && collapseAll && toolbar->actions().contains(collapseAll),
          QStringLiteral("the top-right toolbar carries Collapse All"));
    auto* clearAction = view.findChild<QAction*>(QStringLiteral("searchResultsClear"));
    check(clearAction != nullptr && !clearAction->icon().isNull(),
          QStringLiteral("the top-right toolbar has an icon Clear All Results action"));
    check(clearAction && !clearAction->isEnabled(), QStringLiteral("Clear All Results starts disabled"));

    // A layout written by an older build may still carry a result title; showing the view
    // repairs it before a result replaces the content.
    folder->setTabText(tab, QStringLiteral("References: stale"));
    QCoreApplication::processEvents();
    check(folder->tabText(tab) == QStringLiteral("Search Results"),
          QStringLiteral("a deferred sync repairs a stale saved tab title"));

    const QString alpha = QStringLiteral("/project/src/alpha.cpp");
    const QString beta = QStringLiteral("/project/src/beta.cpp");

    QString activatedPath;
    int activatedLine = 0;
    int activatedColumn = 0;
    int activatedEndLine = 0;
    int activatedEndColumn = 0;
    QString activatedText;
    QObject::connect(
        &view, &SuSearchResultsView::matchActivated, &view,
        [&](const QString& path, int line, int column, int endLine, int endColumn, const QString& matchedText)
    {
        activatedPath = path;
        activatedLine = line;
        activatedColumn = column;
        activatedEndLine = endLine;
        activatedEndColumn = endColumn;
        activatedText = matchedText;
    });

    service->showSnapshot(
        &window, result(QStringLiteral("References: alpha"),
                        { match(beta, 4, 2, QStringLiteral("beta hit"), QStringLiteral("gusu/src/beta.cpp")),
                          match(alpha, 0, 3, QStringLiteral("int main() {"), QStringLiteral("gusu/src/alpha.cpp")) }));

    check(view.title() == QStringLiteral("References: alpha"), QStringLiteral("the result title is kept"));
    check(view.matchCount() == 2 && view.fileCount() == 2, QStringLiteral("the counts come from the model"));
    check(clearAction && clearAction->isEnabled(), QStringLiteral("Clear All Results enables with matches"));
    check(view.windowTitle() == QStringLiteral("Search Results"),
          QStringLiteral("the view title stays constant across results"));
    check(folder->tabText(tab) == QStringLiteral("Search Results"),
          QStringLiteral("the tab text stays constant across results"));

    auto* status = view.findChild<QLabel*>(QStringLiteral("searchResultsStatus"));
    check(status != nullptr, QStringLiteral("the panel has a status line"));
    check(status && status->text() == QStringLiteral("References: alpha, 2 result(s) in 2 file(s)"),
          QStringLiteral("the status line carries the result title and the counts"));

    QAbstractItemModel* model = view.internalView()->model();
    check(model && model->rowCount() == 2, QStringLiteral("the proxy shows one row per file"));
    const QModelIndex alphaGroup = model->index(1, 0);
    check(model->data(alphaGroup, Qt::DisplayRole).toString() == QStringLiteral("gusu/src/alpha.cpp (1)"),
          QStringLiteral("groups are labelled by the project-qualified display path"));
    const QModelIndex alphaMatch = model->index(0, 0, alphaGroup);
    check(model->data(alphaMatch, Qt::DisplayRole).toString() == QStringLiteral("1:4  int main() {"),
          QStringLiteral("a match row shows the coordinates and the source line"));
    QMetaObject::invokeMethod(view.internalView(), "activated", Qt::DirectConnection, Q_ARG(QModelIndex, alphaMatch));
    check(activatedPath == alpha && activatedLine == 1 && activatedColumn == 4,
          QStringLiteral("activation reports one-based start coordinates of the match"));
    check(activatedEndLine == 1 && activatedEndColumn == 7,
          QStringLiteral("activation also reports the one-based end of the match"));
    check(activatedText == QStringLiteral(" ma"),
          QStringLiteral("activation carries the hit text so the editor can re-anchor a stale range"));

    // A group row is not navigable.
    activatedPath.clear();
    QMetaObject::invokeMethod(view.internalView(), "activated", Qt::DirectConnection, Q_ARG(QModelIndex, alphaGroup));
    check(activatedPath.isEmpty(), QStringLiteral("activating a group row navigates nowhere"));

    // An empty answer is still shown, with the base title and the empty status. The title never
    // carries a count, so a layout restored with no result never shows a stale number.
    service->showSnapshot(&window, result(QStringLiteral("References: missing"), {}));
    check(view.matchCount() == 0 && view.fileCount() == 0, QStringLiteral("an empty result has no rows"));
    check(view.windowTitle() == QStringLiteral("Search Results"),
          QStringLiteral("an empty result leaves the view title alone"));
    check(status && status->text() == QStringLiteral("References: missing, no results"),
          QStringLiteral("the empty status names the result"));
    check(clearAction && !clearAction->isEnabled(), QStringLiteral("Clear All Results disables for no matches"));

    // Replacing again rebuilds instead of appending: the session is the owner, and the view
    // applies the whole state, so no row of the previous result can survive.
    service->showSnapshot(&window, result(QStringLiteral("Find in Files: TODO"),
                                          { match(alpha, 1, 0), match(alpha, 3, 0), match(beta, 0, 0) }));
    check(view.matchCount() == 3 && view.fileCount() == 2, QStringLiteral("a replacement result replaces the old one"));
    check(view.windowTitle() == QStringLiteral("Search Results"),
          QStringLiteral("the replacement leaves the view title alone"));
    check(status && status->text() == QStringLiteral("Find in Files: TODO, 3 result(s) in 2 file(s)"),
          QStringLiteral("the status line follows the replacement result"));
    check(model->rowCount() == 2, QStringLiteral("the tree has the new groups only"));

    if (clearAction)
    {
        clearAction->trigger();
    }
    check(view.matchCount() == 0 && view.fileCount() == 0, QStringLiteral("Clear All Results empties the tree"));
    check(status && status->text() == QStringLiteral("No results."),
          QStringLiteral("Clear All Results resets the status to No results."));
    check(!clearAction->isEnabled(), QStringLiteral("Clear All Results disables itself after clearing"));
    check(service->state().session == 0, QStringLiteral("Clear All Results clears the service's session"));

    // A title-less result falls back to the panel name.
    service->showSnapshot(&window, result(QString {}, { match(alpha, 0, 0) }));
    check(status && status->text() == QStringLiteral("1 result(s) in 1 file(s)"),
          QStringLiteral("a title-less result shows only the counts"));
    check(view.windowTitle() == QStringLiteral("Search Results"),
          QStringLiteral("the view title is constant even without a result title"));

    // The rewrite row: Rename shows the current symbol and applies the entered name; Replace
    // shows an empty field while the stream runs. Both are just the applyRequested signal the
    // creator turns into SuSearchResultApplier edits.
    auto* transformRow = view.findChild<QWidget*>(QStringLiteral("searchResultsTransformRow"));
    auto* transformEdit = view.findChild<QLineEdit*>(QStringLiteral("searchResultsTransformEdit"));
    auto* transformApply = view.findChild<QPushButton*>(QStringLiteral("searchResultsTransformApply"));
    auto* summaryLayout = view.findChild<QBoxLayout*>(QStringLiteral("searchResultsSummaryLayout"));
    check(transformRow && transformEdit && transformApply, QStringLiteral("the panel has the rewrite row"));
    check(summaryLayout != nullptr, QStringLiteral("the summary and rewrite controls share a responsive layout"));
    check(transformRow && transformRow->isHidden(), QStringLiteral("a plain result hides the rewrite row"));

    QString appliedValue;
    QObject::connect(&view, &SuSearchResultsView::applyRequested, &view, [&appliedValue](const QString& value)
    {
        appliedValue = value;
    });

    SuSearchResult renameResult =
        result(QStringLiteral("Found references: alpha"),
               { match(alpha, 0, 3, QStringLiteral("int main() {")), match(beta, 1, 2, QStringLiteral("beta hit")) });
    renameResult.options.transform = SuSearchTransform::Rename;
    renameResult.options.subject = QStringLiteral("alpha");
    renameResult.options.valuePattern = QStringLiteral("[A-Za-z_][A-Za-z0-9_]*");
    service->showSnapshot(&window, renameResult);
    check(transformRow && !transformRow->isHidden(), QStringLiteral("a rename result shows the rewrite row"));
    // Responsive layout needs an unconstrained view; the tab folder's layout owns the main
    // view's size, so a second view hangs off a plain child of the same window (same session).
    QWidget host { &window };
    SuSearchResultsView responsive { &host };
    responsive.setupUi(new SuSearchResultsModel { &responsive }, new QcwTreeProxyModel { &responsive }, false, true,
                       true);
    host.show();
    window.show();
    responsive.show();
    QCoreApplication::processEvents();
    check(responsive.matchCount() == 2, QStringLiteral("the responsive panel follows the window session"));
    responsive.resize(1200, 500);
    QCoreApplication::processEvents();
    auto* responsiveLayout = responsive.findChild<QBoxLayout*>(QStringLiteral("searchResultsSummaryLayout"));
    check(responsiveLayout && responsiveLayout->direction() == QBoxLayout::LeftToRight,
          QStringLiteral("a wide panel puts the summary and rewrite controls on one row: width=%1")
              .arg(responsive.width()));
    responsive.resize(400, 500);
    QCoreApplication::processEvents();
    check(responsiveLayout && responsiveLayout->direction() == QBoxLayout::TopToBottom,
          QStringLiteral("a narrow panel stacks the summary and rewrite controls"));
    check(transformEdit && transformEdit->placeholderText() == QStringLiteral("New name"),
          QStringLiteral("rename uses the placeholder instead of a text label"));
    check(transformApply && transformApply->toolTip() == QStringLiteral("Rename"),
          QStringLiteral("the rename button has a tooltip"));
    check(transformEdit && transformEdit->text() == QStringLiteral("alpha"),
          QStringLiteral("the rename field starts with the current symbol"));
    check(transformApply && !transformApply->isEnabled(),
          QStringLiteral("renaming to the same name is not actionable"));
    check(view.matches().size() == 2 && view.searchOptions().transform == SuSearchTransform::Rename,
          QStringLiteral("the panel exposes the matches and rewrite options to the creator"));

    if (transformEdit && transformApply)
    {
        transformEdit->setText(QStringLiteral("alphaRenamed"));
        check(transformApply->isEnabled(), QStringLiteral("a new valid name enables Rename"));
        transformApply->click();
        check(appliedValue == QStringLiteral("alphaRenamed"),
              QStringLiteral("the panel hands the new name to the creator"));

        transformEdit->setText(QStringLiteral("1bad"));
        check(!transformApply->isEnabled(), QStringLiteral("the identifier pattern rejects an invalid name"));

        view.setTransformResult(QStringLiteral("Changed 1 occurrence(s) in 1 file(s)"), true);
        check(!transformApply->isEnabled() && !transformEdit->isEnabled(),
              QStringLiteral("a successful apply disables the rewrite row"));
    }

    SuSearchOptions replaceOptions;
    replaceOptions.transform = SuSearchTransform::Replace;
    const SuSearchSession replaceSession =
        service->beginStream(&window, QStringLiteral("Find in Files: replace"), replaceOptions);
    check(transformRow && !transformRow->isHidden(), QStringLiteral("a replace search shows the rewrite row"));
    check(transformEdit && transformEdit->placeholderText() == QStringLiteral("Replacement text"),
          QStringLiteral("replace uses the placeholder instead of a text label"));
    check(transformApply && transformApply->toolTip() == QStringLiteral("Replace"),
          QStringLiteral("the replace button has a tooltip"));
    check(transformEdit && transformEdit->text().isEmpty(), QStringLiteral("the replace field starts empty"));
    service->append(replaceSession, { match(alpha, 0, 0) });
    service->finish(replaceSession, SuSearchEnd {});
    check(transformEdit && transformApply && transformEdit->isEnabled(),
          QStringLiteral("the replace field is editable after the stream finishes"));
    if (transformEdit && transformApply)
    {
        transformEdit->setText(QStringLiteral("FoundIt"));
        check(transformApply->isEnabled(), QStringLiteral("replace enables Apply for a non-empty value"));
        transformApply->click();
        check(appliedValue == QStringLiteral("FoundIt"),
              QStringLiteral("the panel hands the replacement to the creator"));
    }

    // Streaming: the service's reset/append/end signals drive the status line and the Cancel
    // affordance without resetting the constant view title.
    auto* cancel = view.findChild<QAction*>(QStringLiteral("searchResultsCancel"));
    check(cancel != nullptr, QStringLiteral("the streaming toolbar has a Cancel action"));
    if (clearAction)
    {
        clearAction->trigger();
    }
    check(transformRow && transformRow->isHidden(), QStringLiteral("clearing a rewrite result hides the rewrite row"));
    bool cancelRequested = false;
    if (cancel)
    {
        QObject::connect(&view, &SuSearchResultsView::cancelRequested, &view, [&cancelRequested, service, &window]()
        {
            cancelRequested = true;
            service->cancelSearch(&window);
        });
    }

    const SuSearchSession streamSession =
        service->beginStream(&window, QStringLiteral("Find in Files: TODO"), SuSearchOptions {});
    check(view.isSearching(), QStringLiteral("a stream session puts the panel in the searching state"));
    check(clearAction && !clearAction->isEnabled(), QStringLiteral("Clear All Results is disabled while searching"));
    check(view.title() == QStringLiteral("Find in Files: TODO"), QStringLiteral("the stream title is kept"));
    check(view.windowTitle() == QStringLiteral("Search Results"),
          QStringLiteral("the stream leaves the view title constant"));
    check(status && status->text() == QStringLiteral("Find in Files: TODO, searching..."),
          QStringLiteral("the initial stream status says searching"));
    check(cancel && cancel->isVisible() && cancel->isEnabled(), QStringLiteral("Cancel is offered while streaming"));

    service->append(streamSession,
                    { match(beta, 4, 2, QStringLiteral("beta hit"), QStringLiteral("gusu/src/beta.cpp")),
                      match(alpha, 0, 3, QStringLiteral("int main() {"), QStringLiteral("gusu/src/alpha.cpp")) });
    check(view.matchCount() == 2 && view.fileCount() == 2, QStringLiteral("streamed batches reach the model"));
    check(status && status->text() == QStringLiteral("Find in Files: TODO, searching... 2 result(s) in 2 file(s)"),
          QStringLiteral("the stream status carries live counts"));

    QAbstractItemModel* streamModel = view.internalView()->model();
    const QModelIndex streamBetaGroup = streamModel->index(0, 0);
    const QModelIndex streamAlphaGroup = streamModel->index(1, 0);
    check(view.internalView()->isExpanded(streamBetaGroup) && view.internalView()->isExpanded(streamAlphaGroup),
          QStringLiteral("new streamed groups are expanded"));

    // A group the reader collapsed stays collapsed when a later batch arrives.
    view.internalView()->collapse(streamBetaGroup);
    service->append(streamSession, { match(alpha, 3, 0, QStringLiteral("alpha hit")),
                                     match(beta, 6, 1, QStringLiteral("beta later")) });
    check(view.matchCount() == 4, QStringLiteral("a later batch merges into the stream"));
    const QModelIndex streamBetaGroupAgain = streamModel->index(0, 0);
    check(!view.internalView()->isExpanded(streamBetaGroupAgain),
          QStringLiteral("a user-collapsed streamed group stays collapsed"));

    if (cancel)
    {
        cancel->trigger();
    }
    check(cancelRequested, QStringLiteral("the Cancel action forwards to the service"));
    check(view.isSearching() && status && status->text() == QStringLiteral("Find in Files: TODO, cancelling..."),
          QStringLiteral("the cancelling state is visible"));
    check(cancel && !cancel->isEnabled(), QStringLiteral("Cancel is disabled after the request"));

    SuSearchEnd completed;
    completed.reason = SuSearchEnd::Reason::Completed;
    completed.skippedFiles = 2;
    completed.truncated = true;
    service->finish(streamSession, completed);
    check(!view.isSearching(), QStringLiteral("searchingEnded closes the stream"));
    check(cancel && !cancel->isVisible(), QStringLiteral("Cancel disappears when the stream ends"));
    check(status &&
              status->text() == QStringLiteral("Find in Files: TODO, 4 result(s) in 2 file(s), 2 file(s) skipped, "
                                               "stopped at the match limit"),
          QStringLiteral("the final status carries skipped and truncated details"));

    // Cancelled and failed final statuses.
    const SuSearchSession cancelSession =
        service->beginStream(&window, QStringLiteral("Find in Files: cancel"), SuSearchOptions {});
    service->append(cancelSession, { match(alpha, 0, 0) });
    SuSearchEnd cancelled;
    cancelled.reason = SuSearchEnd::Reason::Cancelled;
    service->finish(cancelSession, cancelled);
    check(status && status->text() == QStringLiteral("Find in Files: cancel, cancelled: 1 result(s) in 1 file(s)"),
          QStringLiteral("a cancelled stream says so"));

    const SuSearchSession failedSession =
        service->beginStream(&window, QStringLiteral("Find in Files: broken"), SuSearchOptions {});
    SuSearchEnd failed;
    failed.reason = SuSearchEnd::Reason::Failed;
    failed.message = QStringLiteral("boom");
    service->finish(failedSession, failed);
    check(status && status->text() == QStringLiteral("Find in Files: broken, search failed: boom"),
          QStringLiteral("a failed stream carries the producer message"));

    const SuSearchSession emptySession =
        service->beginStream(&window, QStringLiteral("Find in Files: empty"), SuSearchOptions {});
    service->finish(emptySession, SuSearchEnd {});
    check(status && status->text() == QStringLiteral("Find in Files: empty, no results"),
          QStringLiteral("an empty completed stream says no results"));
    check(view.windowTitle() == QStringLiteral("Search Results"),
          QStringLiteral("every streaming state leaves the view title constant"));

    SuServices::shutdown();
    return failures == 0 ? 0 : 1;
}
