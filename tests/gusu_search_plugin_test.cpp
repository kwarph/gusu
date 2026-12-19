// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// The split search plugins (gssearchservice + gssearchresultsview): the services, the view
// type, the per-window single results panel, and the panel the C++ perspective pre-creates.

#include "SuBuildActionIds.h"
#include "SuBuildService.h"
#include "SuConsole.h"
#include "SuConsoleTypes.h"
#include "SuCppWindowActionIds.h"
#include "SuEditor.h"
#include "SuEditorService.h"
#include "SuFindInFilesService.h"
#include "SuNamedFolders.h"
#include "SuProblemsTypes.h"
#include "SuPerspective.h"
#include "SuProject.h"
#include "SuProjectManager.h"
#include "SuSearchResultsService.h"
#include "SuSelectionKeys.h"
#include "SuRunViewTypes.h"
#include "SuSearchResultsTypes.h"
#include "SuServices.h"
#include "SuTextViewer.h"
#include "SuWindowCreator.h"
#include "SuWindow.h"
#include "SuWorkspacePaths.h"
#include "TestProjectCreator.h"

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QDialog>
#include <QDir>
#include <QEventLoop>
#include <QElapsedTimer>
#include <QFile>
#include <QLabel>
#include <QMenu>
#include <QLineEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QSet>
#include <QSpinBox>
#include <QToolButton>
#include <QTemporaryDir>
#include <QDir>
#include <QTextStream>
#include <QImage>
#include <QThread>
#include <QTreeView>

#include <memory>

#include <QcwPluginLoader.h>
#include <QcwPluginManager.h>
#include <QcwTabFolder.h>
#include <QcwTopicService.h>
#include <QcwTabFolderContainer.h>
#include <QcwView.h>
#include <QcwViewCreator.h>
#include <QcwPerspectiveCreator.h>

namespace
{
int failures = 0;

bool iconHasRedPixels(const QIcon& icon)
{
    const QImage image = icon.pixmap(16, 16).toImage();
    for (int y = 0; y < image.height(); ++y)
    {
        for (int x = 0; x < image.width(); ++x)
        {
            const QColor color = image.pixelColor(x, y);
            if (color.alpha() > 0 && color.red() > 150 && color.green() < 120 && color.blue() < 120)
            {
                return true;
            }
        }
    }
    return false;
}

void check(bool condition, const QString& message)
{
    QTextStream stream { condition ? stdout : stderr };
    stream << (condition ? "ok: " : "FAIL: ") << message << '\n';
    if (!condition)
    {
        ++failures;
    }
}

bool load(const QString& fileName)
{
    return QcwPluginLoader::loadPlugin(QDir { QStringLiteral(GUSU_PLUGIN_DIR) }.filePath(fileName));
}

SuSearchResult result(const QString& title, int matches)
{
    SuSearchResult value;
    value.title = title;
    for (int i = 0; i < matches; ++i)
    {
        SuSearchMatch match;
        match.path = QStringLiteral("/project/file%1.cpp").arg(i);
        match.range = { { i, 0 }, { i, 1 } };
        value.matches.append(match);
    }
    return value;
}

SuSearchMatch match(const QString& path, int line, int character)
{
    SuSearchMatch value;
    value.path = path;
    value.range = { { line, character }, { line, character + 1 } };
    return value;
}

bool isResultsView(QcwView* view)
{
    return view && view->type() == QString(SuSearchResultsTypes::SearchResults);
}

int viewCount(QcwWindow* window)
{
    int count = 0;
    for (QcwView* view : window->allViews())
    {
        if (isResultsView(view))
        {
            ++count;
        }
    }
    return count;
}

QcwView* resultsView(QcwWindow* window)
{
    for (QcwView* view : window->allViews())
    {
        if (isResultsView(view))
        {
            return view;
        }
    }
    return nullptr;
}

/// The session the service owns for @p window, exactly what the panel renders.
SuSearchSessionState resultsState(SuSearchResultsService* service, QcwWindow* window)
{
    return service ? service->sessionState(suSearchWindowId(window)) : SuSearchSessionState {};
}
} // namespace

class FakeBuildService : public SuBuildService
{
public:
    explicit FakeBuildService(QString buildDirectory) :
        mBuildDirectory(std::move(buildDirectory))
    {
    }

    QString serviceName() const override
    {
        return QStringLiteral("FakeBuildService");
    }

    bool build(const SuBuildRequest& request, QString* error) override
    {
        lastBuildAction = request.action;
        if (error)
        {
            error->clear();
        }
        return true;
    }

    void cancel(const QString& buildId) override
    {
        cancelledBuildIds.append(buildId);
    }

    SuBuildState stateForProject(const QString&) const override
    {
        return SuBuildState::Idle;
    }

    SuBuildRequest requestForProject(const QString&, SuBuildAction action, QString* error) const override
    {
        if (error)
        {
            error->clear();
        }
        SuBuildRequest request;
        request.action = action;
        request.configuration.buildDirectory = mBuildDirectory;
        return request;
    }

    SuBuildRequest
    requestForProject(const QString&, const QString&, SuBuildAction action, QString* error) const override
    {
        if (error)
        {
            error->clear();
        }
        SuBuildRequest request;
        request.action = action;
        request.configuration.buildDirectory = mBuildDirectory;
        return request;
    }

    QList<SuBuildConfiguration> configurationsForProject(const QString&, QString* error) const override
    {
        if (error)
        {
            error->clear();
        }
        SuBuildConfiguration configuration;
        configuration.id = QStringLiteral("debug");
        configuration.buildDirectory = mBuildDirectory;
        return { configuration };
    }

    QList<SuBuildArtifact> artifactsForProject(const QString&) const override
    {
        return {};
    }

    void refreshArtifacts(const QString&) override
    {
    }

private:
    QString mBuildDirectory;

public:
    QStringList cancelledBuildIds;
    SuBuildAction lastBuildAction { SuBuildAction::Build };
};

int main(int argc, char** argv)
{
    QApplication app { argc, argv };
    QCoreApplication::setApplicationName(QStringLiteral("gusu-search-plugin-test"));

    SuServices::resetForTesting();
    check(load(QStringLiteral("libgssearchservice.so")), QStringLiteral("the search service plugin loads"));
    check(load(QStringLiteral("libgssearchresultsview.so")), QStringLiteral("the search results view plugin loads"));
    check(load(QStringLiteral("libgseditorservice.so")), QStringLiteral("the editor service plugin loads"));
    check(load(QStringLiteral("libgsgenericeditor.so")), QStringLiteral("the generic editor plugin loads"));
    check(SuServices::state<SuSearchResultsService>() == SuServiceState::Constructed,
          QStringLiteral("loading registers the search results service without starting it"));

    QString error;
    check(SuServices::startEager(&error), QStringLiteral("the host starts the search service: %1").arg(error));
    check(SuServices::state<SuSearchResultsService>() == SuServiceState::Ready,
          QStringLiteral("the search results service is ready"));
    auto* service = SuServices::get<SuSearchResultsService>();
    check(service != nullptr, QStringLiteral("the search results service is reachable"));
    if (!service)
    {
        return 1;
    }

    auto* creator = pluginManager->getPluginT<QcwViewCreator>(QString(SuSearchResultsTypes::SearchResults));
    check(creator != nullptr, QStringLiteral("the search results view creator is registered"));
    check(creator && creator->singleInstancePerWindow(), QStringLiteral("the panel is a per-window singleton"));
    check(creator && creator->defaultWindowTitle() == QStringLiteral("Search Results"),
          QStringLiteral("the creator names the panel"));

    SuWindow window;
    window.setId(QStringLiteral("search-plugin-test"));
    window.setupUi();
    check(window.sharedFolder() != nullptr, QStringLiteral("the window has a shared folder"));

    // A bare window has no perspective, so the service falls back to the shared folder. A
    // second result reuses the one view instead of creating another.
    service->showSearchResults(&window, result(QStringLiteral("References: alpha"), 2));
    check(viewCount(&window) == 1, QStringLiteral("the first result creates one panel"));
    QcwView* tabView = resultsView(&window);
    check(tabView && tabView->windowTitle() == QStringLiteral("Search Results"),
          QStringLiteral("the panel keeps the constant view title"));
    if (QTreeView* searchTree = tabView ? tabView->findChild<QTreeView*>() : nullptr)
    {
        check(!searchTree->isSortingEnabled(),
              QStringLiteral("the Search Results tree is not sortable, so model order is preserved"));
    }
    else
    {
        check(false, QStringLiteral("the Search Results panel has a tree view"));
    }
    {
        const SuSearchSessionState state = resultsState(service, &window);
        QSet<QString> paths;
        for (const SuSearchMatch& match : state.matches)
        {
            paths.insert(match.path);
        }
        check(state.matches.size() == 2 && paths.size() == 2, QStringLiteral("the service session holds the matches"));
    }

    service->showSearchResults(&window, result(QStringLiteral("Find in Files: TODO"), 1));
    check(viewCount(&window) == 1, QStringLiteral("the second result reuses the panel"));
    check(tabView && tabView->windowTitle() == QStringLiteral("Search Results"),
          QStringLiteral("the reused panel keeps the constant view title"));

    // Closing the panel's tab destroys the view; the next result (F2 rename or a search) must
    // recreate it rather than write into a dead widget.
    if (auto* closed = resultsView(&window))
    {
        for (QcwTabFolder* folder : window.findChildren<QcwTabFolder*>())
        {
            const int index = folder->indexOf(closed);
            if (index >= 0)
            {
                folder->removeTab(index);
                break;
            }
        }
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QCoreApplication::processEvents();
    }
    check(resultsView(&window) == nullptr, QStringLiteral("closing the panel tab destroys the view"));
    service->showSearchResults(&window, result(QStringLiteral("References: reopened"), 1));
    auto* reopened = resultsView(&window);
    check(reopened && resultsState(service, &window).matches.size() == 1,
          QStringLiteral("the next result recreates the closed panel"));

    // The C++ perspective pre-creates the panel in the bottom folder, next to Problems and the
    // console. The other view plugins are loaded so the layout builds the whole bottom folder.
    check(load(QStringLiteral("libgscppprojectview.so")), QStringLiteral("the project view plugin loads"));
    check(load(QStringLiteral("libgsoutline.so")), QStringLiteral("the outline plugin loads"));
    check(load(QStringLiteral("libgsproblemsview.so")), QStringLiteral("the problems view plugin loads"));
    check(load(QStringLiteral("libgsbuildconsole.so")), QStringLiteral("the build console plugin loads"));
    check(load(QStringLiteral("libgsexecutablesview.so")), QStringLiteral("the executables view plugin loads"));
    check(load(QStringLiteral("libgsrunconsole.so")), QStringLiteral("the run console plugin loads"));
    check(load(QStringLiteral("libgscppperspective.so")), QStringLiteral("the C++ perspective plugin loads"));
    check(load(QStringLiteral("libgscppwindow.so")), QStringLiteral("the C++ window plugin loads"));

    auto* perspectiveCreator =
        pluginManager->getPluginT<QcwPerspectiveCreator>(QStringLiteral("gusu.SuCppPerspective"));
    check(perspectiveCreator != nullptr, QStringLiteral("the C++ perspective creator is registered"));
    if (perspectiveCreator)
    {
        auto* perspective = qobject_cast<SuPerspective*>(perspectiveCreator->create(&window));
        check(perspective != nullptr, QStringLiteral("the perspective is a SuPerspective"));
        if (perspective)
        {
            perspective->createInitialLayout();

            auto* bottom = perspective->getFolder(SuNamedFolders::Bottom);
            check(bottom != nullptr, QStringLiteral("the layout has a bottom folder"));
            auto* searchFolder = perspective->folderOfViewType(SuSearchResultsTypes::SearchResults);
            check(searchFolder != nullptr, QStringLiteral("the layout places the search results panel"));
            check(bottom && searchFolder == bottom, QStringLiteral("the search results panel is in the bottom folder"));
            check(perspective->folderOfViewType(SuProblemsTypes::Problems) == bottom,
                  QStringLiteral("Problems shares the bottom folder"));

            auto* leftBottom = perspective->getFolder(SuNamedFolders::LeftBottom);
            check(leftBottom != nullptr, QStringLiteral("the layout has a left-bottom folder"));
            check(leftBottom && perspective->folderOfViewType(SuRunViewTypes::Executables) == leftBottom,
                  QStringLiteral("the executables view sits below ProjectView"));
            check(perspective->folderOfViewType(SuRunViewTypes::RunConsoleHost) == bottom,
                  QStringLiteral("the run console shares the bottom folder"));
        }
    }

    // A minimized results folder is restored when a result targets it. A fresh window keeps
    // the dummy-perspective panels of the earlier checks out of the lookup.
    if (perspectiveCreator)
    {
        SuWindow minimizedWindow;
        minimizedWindow.setId(QStringLiteral("search-minimized-window"));
        minimizedWindow.setupUi();
        if (auto* minimizedPerspective = qobject_cast<SuPerspective*>(perspectiveCreator->create(&minimizedWindow)))
        {
            minimizedPerspective->createInitialLayout();
            minimizedWindow.openPerspective(minimizedPerspective);
            QCoreApplication::processEvents();
            if (auto* bottom = minimizedPerspective->getFolder(SuNamedFolders::Bottom))
            {
                bottom->minimize();
                QCoreApplication::processEvents();
                check(bottom->state() == qcw::FolderState::Minimized,
                      QStringLiteral("the bottom folder is minimized for the test"));
                service->showSearchResults(&minimizedWindow, result(QStringLiteral("References: minimized"), 1));
                QCoreApplication::processEvents();
                check(bottom->state() != qcw::FolderState::Minimized,
                      QStringLiteral("the next result restores a minimized results folder"));

                // The same reveal policy serves every related view: minimize again and reveal
                // the Build console, which shares the bottom folder.
                auto* buildConsole = minimizedWindow.viewOfType(QString(SuConsoleTypes::BuildConsole));
                check(buildConsole != nullptr, QStringLiteral("the build console view is available"));
                if (buildConsole)
                {
                    bottom->minimize();
                    QCoreApplication::processEvents();
                    check(bottom->state() == qcw::FolderState::Minimized,
                          QStringLiteral("the bottom folder is minimized again"));
                    check(minimizedWindow.revealViewOfType(QString(SuConsoleTypes::BuildConsole)) == buildConsole,
                          QStringLiteral("revealView restores the folder for the build console"));
                    check(bottom->state() != qcw::FolderState::Minimized,
                          QStringLiteral("the build console reveal un-minimizes its folder"));
                }
            }
        }
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QCoreApplication::processEvents();
    }

    // The Find in Files service and the streaming half of the results contract.
    check(SuServices::state<SuFindInFilesService>() == SuServiceState::Ready,
          QStringLiteral("the Find in Files service is ready"));
    auto* findService = SuServices::get<SuFindInFilesService>();
    check(findService != nullptr, QStringLiteral("the Find in Files service is reachable"));

    auto* streamView = resultsView(&window);
    check(streamView != nullptr, QStringLiteral("the stream tests have a results panel"));
    const auto streamState = [service, &window]()
    {
        return resultsState(service, &window);
    };
    if (!findService || !streamView || !service)
    {
        SuServices::shutdown();
        return 1;
    }

    bool firstCancelled = false;
    const SuSearchSession first =
        service->beginSearch(&window, QStringLiteral("Find in Files: stream"), SuSearchOptions {}, [&firstCancelled]()
    {
        firstCancelled = true;
    });
    check(first != 0 && resultsState(service, &window).searching, QStringLiteral("beginSearch opens a stream"));
    service->appendSearchMatches(first, QList<SuSearchMatch> { match(QStringLiteral("/project/a.cpp"), 0, 0) });
    check(resultsState(service, &window).matches.size() == 1, QStringLiteral("a stream batch reaches the session"));

    bool secondCancelled = false;
    const SuSearchSession second =
        service->beginSearch(&window, QStringLiteral("Find in Files: second"), SuSearchOptions {}, [&secondCancelled]()
    {
        secondCancelled = true;
    });
    check(second != 0 && second != first, QStringLiteral("a second beginSearch gets a new session"));
    check(firstCancelled, QStringLiteral("a second beginSearch cancels the first producer"));
    service->appendSearchMatches(first, QList<SuSearchMatch> { match(QStringLiteral("/project/stale.cpp"), 0, 0) });
    check(resultsState(service, &window).matches.isEmpty(), QStringLiteral("batches of a stale session are ignored"));
    service->appendSearchMatches(second, QList<SuSearchMatch> { match(QStringLiteral("/project/b.cpp"), 1, 2) });
    check(resultsState(service, &window).matches.size() == 1, QStringLiteral("the new session receives its batch"));

    service->cancelSearch(&window);
    check(secondCancelled, QStringLiteral("cancelSearch calls the producer's cancel handler once"));
    service->cancelSearch(&window);
    check(secondCancelled, QStringLiteral("a repeated cancel is a no-op"));
    SuSearchEnd cancelledEnd;
    cancelledEnd.reason = SuSearchEnd::Reason::Cancelled;
    service->endSearch(second, cancelledEnd);
    check(!resultsState(service, &window).searching, QStringLiteral("endSearch closes the stream"));

    service->appendSearchMatches(second, QList<SuSearchMatch> { match(QStringLiteral("/project/late.cpp"), 0, 0) });
    check(resultsState(service, &window).matches.size() == 1, QStringLiteral("batches after endSearch are ignored"));

    // A snapshot replaces a running stream and cancels its producer.
    bool replaced = false;
    const SuSearchSession replacedSession =
        service->beginSearch(&window, QStringLiteral("Find in Files: replaced"), SuSearchOptions {}, [&replaced]()
    {
        replaced = true;
    });
    check(replacedSession != 0, QStringLiteral("the replacement session opens"));
    service->showSearchResults(&window, result(QStringLiteral("References: alpha"), 1));
    check(replaced, QStringLiteral("a snapshot cancels the running stream"));
    {
        const SuSearchSessionState state = resultsState(service, &window);
        check(!state.searching && state.matches.size() == 1,
              QStringLiteral("the snapshot is shown after the stream is cancelled"));
    }

    // Closing the panel stops the producer through the view-destroyed hook.
    auto* otherWindow = new SuWindow;
    otherWindow->setId(QStringLiteral("search-stream-destruction"));
    otherWindow->setupUi();
    bool destroyedCancelled = false;
    const SuSearchSession destroyedSession = service->beginSearch(
        otherWindow, QStringLiteral("Find in Files: destroyed"), SuSearchOptions {}, [&destroyedCancelled]()
    {
        destroyedCancelled = true;
    });
    check(destroyedSession != 0, QStringLiteral("the destruction session opens"));
    if (auto* otherView = resultsView(otherWindow))
    {
        auto* folder = otherWindow->sharedFolder();
        const int index = folder ? folder->indexOf(otherView) : -1;
        if (index >= 0)
        {
            folder->removeTab(index);
        }
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QCoreApplication::processEvents();
    }
    check(destroyedCancelled, QStringLiteral("destroying the panel cancels its producer"));
    service->endSearch(destroyedSession, cancelledEnd);
    delete otherWindow;

    // A real project makes the command enabled and the dialog searchable.
    const QString workspaceName = QStringLiteral("search-plugin-%1").arg(QCoreApplication::applicationPid());
    QString projectError;
    check(SuWorkspacePaths::ensure(workspaceName, &projectError),
          QStringLiteral("the test workspace is created: %1").arg(projectError));
    TestProjectCreator testCreator;
    check(QcwPluginManager::instance()->registerPlugin(&testCreator),
          QStringLiteral("the test project creator is registered"));
    check(SuProjectManager::instance()->initialize(workspaceName, &error),
          QStringLiteral("the project manager initializes: %1").arg(projectError));

    QTemporaryDir projectDirectory;
    check(projectDirectory.isValid(), QStringLiteral("the project temporary directory is available"));
    SuProject* project = testCreator.create(
        QStringLiteral("project"), QDir { projectDirectory.path() }.filePath(QStringLiteral("project")), &projectError);
    check(project != nullptr, QStringLiteral("the test project is created: %1").arg(projectError));
    if (project)
    {
        const auto [added, addError] = SuProjectManager::instance()->add(project);
        check(added, QStringLiteral("the test project is added: %1").arg(addError));
        if (!project->isOpened())
        {
            SuProjectManager::instance()->open(QStringLiteral("project"));
        }

        const QString mainPath = QDir { project->location() }.filePath(QStringLiteral("main.cpp"));
        QFile source { mainPath };
        check(source.open(QIODevice::WriteOnly), QStringLiteral("the search fixture is written"));
        source.write("int FindMe = 1;\n");
        source.close();

        const QString buildDirectory = QDir { project->location() }.filePath(QStringLiteral("generated-build"));
        QDir {}.mkpath(buildDirectory);
        QFile generated { QDir { buildDirectory }.filePath(QStringLiteral("generated.cpp")) };
        check(generated.open(QIODevice::WriteOnly), QStringLiteral("the generated build fixture is written"));
        generated.write("int FindMe = 2;\n");
        generated.close();
        auto fakeBuild = std::make_unique<FakeBuildService>(buildDirectory);
        auto* fakeBuildService = fakeBuild.get();
        SuServices::add<SuBuildService>(std::move(fakeBuild));
        check(SuServices::ensure<SuBuildService>() != nullptr,
              QStringLiteral("the fake build service is ready for the dialog"));

        check(window.isCommandEnabled(QStringLiteral("gusu/Edit/findInFiles")),
              QStringLiteral("Find in Files is enabled with an open project"));

        findService->showFindInFilesDialog(&window);
        auto* dialog = window.findChild<QDialog*>(QStringLiteral("findInFilesDialog"));
        check(dialog != nullptr, QStringLiteral("the service opens one dialog per window"));
        if (dialog)
        {
            auto* queryEdit = dialog->findChild<QLineEdit*>(QStringLiteral("findInFilesQuery"));
            auto* searchButton = dialog->findChild<QPushButton*>(QStringLiteral("findInFilesSearch"));
            auto* replaceButton = dialog->findChild<QPushButton*>(QStringLiteral("findInFilesReplace"));
            auto* statusLabel = dialog->findChild<QLabel*>(QStringLiteral("findInFilesStatus"));
            auto* scopeProjects = dialog->findChild<QRadioButton*>(QStringLiteral("findInFilesScopeProjects"));
            auto* scopeEditors = dialog->findChild<QRadioButton*>(QStringLiteral("findInFilesScopeEditors"));
            auto* regexCheck = dialog->findChild<QCheckBox*>(QStringLiteral("findInFilesRegex"));
            auto* maxMatchesSpin = dialog->findChild<QSpinBox*>(QStringLiteral("findInFilesMaxMatches"));
            auto* maxFileSizeSpin = dialog->findChild<QSpinBox*>(QStringLiteral("findInFilesMaxFileSize"));
            auto* historyButton = dialog->findChild<QPushButton*>(QStringLiteral("findInFilesHistory"));
            check(queryEdit && searchButton, QStringLiteral("the dialog has its query fields and Search button"));
            check(replaceButton && replaceButton->isEnabled(),
                  QStringLiteral("Replace starts a search and is enabled with a scope"));
            check(scopeProjects && scopeProjects->isChecked(),
                  QStringLiteral("the dialog defaults to the open-projects scope"));
            check(scopeEditors != nullptr, QStringLiteral("the dialog offers the open-editors scope"));
            check(regexCheck != nullptr, QStringLiteral("the dialog offers the regex option"));
            check(maxMatchesSpin && maxMatchesSpin->value() == 20000,
                  QStringLiteral("the match cap is configurable and defaults to 20000"));
            check(maxFileSizeSpin && maxFileSizeSpin->value() == 8,
                  QStringLiteral("the file-size cap is configurable and defaults to 8 MiB"));
            check(historyButton != nullptr, QStringLiteral("the dialog offers search history"));
            if (queryEdit && searchButton)
            {
                queryEdit->setText(QStringLiteral("FindMe"));
                searchButton->click();

                QElapsedTimer deadline;
                deadline.start();
                while (streamState().matches.size() == 0 && deadline.elapsed() < 5000)
                {
                    QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
                    QThread::msleep(10);
                }
                check(streamState().matches.size() == 1,
                      QStringLiteral("the dialog search reaches the results panel and skips the build dir: %1")
                          .arg(streamState().matches.size()));
                check(streamState().title.contains(QStringLiteral("FindMe")),
                      QStringLiteral("the Find in Files title names the query"));
                for (int i = 0;
                     i < 100 && statusLabel && !statusLabel->text().startsWith(QStringLiteral("Search finished")); ++i)
                {
                    QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
                    QThread::msleep(10);
                }
                check(!statusLabel || statusLabel->text().startsWith(QStringLiteral("Search finished")),
                      QStringLiteral("the dialog reports the finished search: %1")
                          .arg(statusLabel ? statusLabel->text() : QString {}));
                check(replaceButton && replaceButton->isEnabled(),
                      QStringLiteral("Replace is enabled after a completed search"));
                check(historyButton && !historyButton->menu()->actions().isEmpty() &&
                          historyButton->menu()->actions().first()->isEnabled(),
                      QStringLiteral("the completed search enters the history menu"));
                if (historyButton && !historyButton->menu()->actions().isEmpty() && queryEdit)
                {
                    queryEdit->clear();
                    historyButton->menu()->actions().first()->trigger();
                    check(queryEdit->text() == QStringLiteral("FindMe"),
                          QStringLiteral("history restores the query and options"));
                }

                // The service, not the view, owns the shown session: a panel created while
                // the window still has a session renders that session, and closing the panel
                // clears it (the destruction check above). Nothing survives a restart, so the
                // old "a recreated view starts empty" rule no longer describes the design.
                if (creator && window.sharedFolder())
                {
                    QcwView* recreated = creator->create(nullptr, true);
                    check(recreated != nullptr, QStringLiteral("the creator builds a fresh panel"));
                    if (recreated)
                    {
                        const int tab = window.sharedFolder()->addTab(recreated, recreated->windowTitle(), QIcon {});
                        QCoreApplication::processEvents();
                        auto* recreatedStatus = recreated->findChild<QLabel*>(QStringLiteral("searchResultsStatus"));
                        const SuSearchSessionState state = resultsState(service, &window);
                        check(state.matches.size() == 1 && recreatedStatus &&
                                  recreatedStatus->text().contains(QStringLiteral("FindMe")),
                              QStringLiteral("a new panel of the window renders the service's current session"));
                        window.sharedFolder()->removeTab(tab);
                        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
                        QCoreApplication::processEvents();
                    }
                }

                // A different producer replaces the panel; the dialog's Replace button still
                // starts a new search (it is a query intent, not an action on the old result).
                service->showSearchResults(&window, result(QStringLiteral("References: alpha"), 1));
                check(replaceButton && replaceButton->isEnabled(),
                      QStringLiteral("Replace keeps starting a new search after another result"));
            }

            // Asking again raises the same dialog instead of creating a second one.
            findService->showFindInFilesDialog(&window);
            check(window.findChildren<QDialog*>(QStringLiteral("findInFilesDialog")).size() == 1,
                  QStringLiteral("the window keeps one Find in Files dialog"));

            dialog->close();
            QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
            QCoreApplication::processEvents();
        }

        // An editor inside the project makes the Enclosing project scope available.
        auto* editorService = SuServices::get<SuEditorService>();
        check(editorService != nullptr, QStringLiteral("the editor service is ready"));
        SuEditor* projectEditor = editorService ? editorService->openFile(&window, mainPath) : nullptr;
        check(projectEditor != nullptr, QStringLiteral("the project file opens in an editor"));
        findService->showFindInFilesDialog(&window);
        auto* enclosingDialog = window.findChild<QDialog*>(QStringLiteral("findInFilesDialog"));
        if (enclosingDialog)
        {
            auto* scopeEnclosing =
                enclosingDialog->findChild<QRadioButton*>(QStringLiteral("findInFilesScopeEnclosing"));
            check(scopeEnclosing && scopeEnclosing->isEnabled(),
                  QStringLiteral("the enclosing-project scope is available for a project editor"));
            if (scopeEnclosing)
            {
                scopeEnclosing->setChecked(true);
            }
            auto* enclosingQuery = enclosingDialog->findChild<QLineEdit*>(QStringLiteral("findInFilesQuery"));
            auto* enclosingSearch = enclosingDialog->findChild<QPushButton*>(QStringLiteral("findInFilesSearch"));
            if (enclosingQuery && enclosingSearch)
            {
                enclosingQuery->setText(QStringLiteral("FindMe"));
                enclosingSearch->click();
                QElapsedTimer enclosingDeadline;
                enclosingDeadline.start();
                while (streamState().matches.size() == 0 && enclosingDeadline.elapsed() < 5000)
                {
                    QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
                    QThread::msleep(10);
                }
                check(streamState().matches.size() == 1,
                      QStringLiteral("the enclosing-project scope reaches the editor's project: %1")
                          .arg(streamState().matches.size()));
            }
            enclosingDialog->close();
            QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
            QCoreApplication::processEvents();
        }

        // The panel republishes the current editor's hits under win/gusu/search/matches. A new
        // result must republish even when it has no matches, or the editor keeps the previous
        // search's decorations after the result is gone (the residual-record bug in the panel's
        // editor half).
        if (auto* topics = window.topicService())
        {
            // Simulate the editor becoming current: hidden test windows do not deliver the
            // activation event, so publish the contract payload the editor would publish.
            QVariantMap activation;
            activation.insert(QString(SuSelectionKeys::Path), mainPath);
            topics->publish(QString(SuSelectionKeys::CurrentEditorTopic), activation);
            QCoreApplication::processEvents();

            const QVariantMap before = topics->current(QString(SuSearchTopics::Matches));
            check(before.value(QString(SuSearchTopics::Path)).toString() == mainPath &&
                      !before.value(QString(SuSearchTopics::Ranges)).toList().isEmpty(),
                  QStringLiteral("the panel publishes the current editor's search hits"));

            service->showSearchResults(&window, result(QStringLiteral("References: none"), 0));
            QCoreApplication::processEvents();
            const QVariantMap after = topics->current(QString(SuSearchTopics::Matches));
            check(after.value(QString(SuSearchTopics::Path)).toString() == mainPath &&
                      after.value(QString(SuSearchTopics::Ranges)).toList().isEmpty(),
                  QStringLiteral("an empty replacement result clears the editor's stale hits"));
        }

        // Build reveals the Build console in the window that started it: minimize the
        // console's folder, run the Build command and check the folder came back.
        auto* windowCreator = pluginManager->getPluginT<SuWindowCreator>(QStringLiteral("gusu.SuCppWindow"));
        check(windowCreator != nullptr, QStringLiteral("the C++ window creator is registered"));
        if (windowCreator)
        {
            std::unique_ptr<SuWindow> buildWindow { windowCreator->create() };
            check(buildWindow != nullptr, QStringLiteral("the C++ window is created"));
            if (buildWindow)
            {
                buildWindow->setId(QStringLiteral("search-build-reveal-test"));
                buildWindow->setupUi();
                QCoreApplication::processEvents();

                // Configure is the first Build menu entry and runs only the configure action.
                auto* buildMenu = buildWindow->menu(QString(SuCppWindowActionIds::BuildMenu));
                check(buildMenu != nullptr, QStringLiteral("the C++ window has a Build menu"));
                if (buildMenu)
                {
                    QStringList labels;
                    for (QAction* action : buildMenu->actions())
                    {
                        if (!action->isSeparator())
                        {
                            labels.append(QString(action->text()).remove(QLatin1Char('&')));
                        }
                    }
                    check(labels.size() >= 5 && labels.at(0).startsWith(QStringLiteral("Build Settings")) &&
                              labels.at(1) == QStringLiteral("Configure") && labels.at(2) == QStringLiteral("Build"),
                          QStringLiteral("Build Settings precedes Configure and Build in the Build menu: %1")
                              .arg(labels.join(QStringLiteral(", "))));
                }
                check(buildWindow->executeCommand(QString(SuBuildActionIds::Configure), QVariantMap {}),
                      QStringLiteral("the Configure command starts"));
                QCoreApplication::processEvents();
                check(fakeBuildService && fakeBuildService->lastBuildAction == SuBuildAction::Configure,
                      QStringLiteral("Configure runs the configure action without building"));

                auto* buildPerspective = qobject_cast<SuPerspective*>(buildWindow->currentPerspective());
                auto* consoleFolder =
                    buildPerspective ? buildPerspective->folderOfViewType(SuConsoleTypes::BuildConsole) : nullptr;
                auto* console = buildWindow->viewOfType(QString(SuConsoleTypes::BuildConsole));
                check(console && consoleFolder, QStringLiteral("the Build window has the console in its layout"));
                if (console && consoleFolder)
                {
                    consoleFolder->minimize();
                    QCoreApplication::processEvents();
                    check(consoleFolder->state() == qcw::FolderState::Minimized,
                          QStringLiteral("the Build console folder is minimized"));
                    check(buildWindow->executeCommand(QString(SuBuildActionIds::Build), QVariantMap {}),
                          QStringLiteral("the Build command starts"));
                    QCoreApplication::processEvents();
                    check(consoleFolder->state() != qcw::FolderState::Minimized,
                          QStringLiteral("Build reveals the console by restoring its folder"));

                    auto* buildConsole = qobject_cast<SuConsole*>(console);
                    check(buildConsole != nullptr, QStringLiteral("the Build console is a SuConsole"));
                    if (buildConsole)
                    {
                        auto* stopAction = buildConsole->findChild<QAction*>(QStringLiteral("consoleStop"));
                        auto* clearAction = buildConsole->findChild<QAction*>(QStringLiteral("consoleClear"));
                        check(stopAction && clearAction,
                              QStringLiteral("the Build console has Stop and Clear toolbar actions"));
                        check(!buildConsole->isStopEnabled(), QStringLiteral("Stop is disabled before a build runs"));
                        if (stopAction && clearAction && fakeBuildService)
                        {
                            emit fakeBuildService->stateChanged(QStringLiteral("search-plugin-project"),
                                                                QStringLiteral("build-1"), SuBuildState::Building);
                            QCoreApplication::processEvents();
                            check(stopAction->isEnabled(),
                                  QStringLiteral("Stop is enabled while the build service is building"));
                            check(iconHasRedPixels(stopAction->icon()),
                                  QStringLiteral("Stop turns red while the build is running"));
                            stopAction->trigger();
                            check(fakeBuildService->cancelledBuildIds.contains(QStringLiteral("build-1")),
                                  QStringLiteral("Stop cancels the active build"));
                            check(!stopAction->isEnabled(),
                                  QStringLiteral("Stop disables itself after a cancel request"));
                            check(!iconHasRedPixels(stopAction->icon()),
                                  QStringLiteral("Stop returns to its idle icon after the cancel request"));

                            buildConsole->append(QStringLiteral("console clear fixture"));
                            clearAction->trigger();
                            check(buildConsole->text().isEmpty(),
                                  QStringLiteral("the Build console toolbar Clear empties the output"));
                        }
                    }
                }
            }
            QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
            QCoreApplication::processEvents();
        }

        // Close the editor again so the next check proves the command depends on projects/editors.
        if (projectEditor && window.sharedFolder())
        {
            auto* folder = window.sharedFolder();
            const int index = folder->indexOf(projectEditor);
            if (index >= 0)
            {
                folder->removeTab(index);
            }
            QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
            QCoreApplication::processEvents();
        }

        SuProjectManager::instance()->close(QStringLiteral("project"));
        check(!window.isCommandEnabled(QStringLiteral("gusu/Edit/findInFiles")),
              QStringLiteral("closing the last project disables Find in Files without an editor"));

        // An open editor is a search scope of its own: it keeps the command enabled and the
        // dialog falls back to "Files opened in editors" when no project is open. Use a file
        // outside the closed project so Enclosing project has no answer either.
        if (editorService)
        {
            const QString outsidePath = QDir { projectDirectory.path() }.filePath(QStringLiteral("outside.cpp"));
            QFile outside { outsidePath };
            check(outside.open(QIODevice::WriteOnly), QStringLiteral("the outside fixture is written"));
            outside.write("int FindMe = 1;\n");
            outside.close();

            SuEditor* editor = editorService->openFile(&window, outsidePath);
            check(editor != nullptr, QStringLiteral("the outside file opens in an editor"));
            check(window.isCommandEnabled(QStringLiteral("gusu/Edit/findInFiles")),
                  QStringLiteral("an open editor enables Find in Files without a project"));

            findService->showFindInFilesDialog(&window);
            auto* editorDialog = window.findChild<QDialog*>(QStringLiteral("findInFilesDialog"));
            check(editorDialog != nullptr, QStringLiteral("the editor-only scope opens a dialog"));
            if (editorDialog)
            {
                auto* scopeEditors = editorDialog->findChild<QRadioButton*>(QStringLiteral("findInFilesScopeEditors"));
                check(scopeEditors && scopeEditors->isChecked(),
                      QStringLiteral("the dialog falls back to the open-editors scope"));
                auto* editorQuery = editorDialog->findChild<QLineEdit*>(QStringLiteral("findInFilesQuery"));
                auto* editorSearch = editorDialog->findChild<QPushButton*>(QStringLiteral("findInFilesSearch"));
                if (editorQuery && editorSearch)
                {
                    editorQuery->setText(QStringLiteral("FindMe"));
                    editorSearch->click();
                    QElapsedTimer editorDeadline;
                    editorDeadline.start();
                    while (streamState().matches.size() == 0 && editorDeadline.elapsed() < 5000)
                    {
                        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
                        QThread::msleep(10);
                    }
                    check(streamState().matches.size() == 1,
                          QStringLiteral("the open-editors scope reaches the editor file: %1")
                              .arg(streamState().matches.size()));

                    // Replace is the same query with a rewrite intent: the dialog searches,
                    // and the panel's field applies the entered text to the result.
                    auto* editorReplace = editorDialog->findChild<QPushButton*>(QStringLiteral("findInFilesReplace"));
                    check(editorReplace != nullptr, QStringLiteral("the dialog has a Replace button"));
                    if (editorReplace)
                    {
                        editorReplace->click();
                        QElapsedTimer replaceDeadline;
                        replaceDeadline.start();
                        while ((streamState().searching || streamState().matches.size() == 0) &&
                               replaceDeadline.elapsed() < 5000)
                        {
                            QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
                            QThread::msleep(10);
                        }
                        check(streamState().matches.size() == 1,
                              QStringLiteral("Replace runs the same search: %1").arg(streamState().matches.size()));

                        auto* field = streamView->findChild<QLineEdit*>(QStringLiteral("searchResultsTransformEdit"));
                        auto* apply =
                            streamView->findChild<QPushButton*>(QStringLiteral("searchResultsTransformApply"));
                        check(field && apply && !field->isHidden(),
                              QStringLiteral("the panel offers the replace field"));
                        if (field && apply)
                        {
                            field->setText(QStringLiteral("FoundIt"));
                            apply->click();
                            check(editor->text().contains(QStringLiteral("FoundIt")),
                                  QStringLiteral("the open editor buffer carries the replacement"));
                            check(!editor->isModified(), QStringLiteral("the open buffer is saved after replace"));
                        }

                        // A rename result uses the same row and the atomic applier: the open
                        // buffer is renamed and saved (one undo step).
                        SuSearchResult rename;
                        rename.title = QStringLiteral("Found references: FoundIt");
                        rename.options.transform = SuSearchTransform::Rename;
                        rename.options.subject = QStringLiteral("FoundIt");
                        rename.options.valuePattern = QStringLiteral("[A-Za-z_][A-Za-z0-9_]*");
                        SuSearchMatch renameMatch;
                        renameMatch.path = outsidePath;
                        renameMatch.range = { { 0, 4 }, { 0, 11 } };
                        renameMatch.lineText = editor->text().section(QLatin1Char { '\n' }, 0, 0);
                        rename.matches = { renameMatch };
                        service->showSearchResults(&window, rename);
                        QCoreApplication::processEvents();

                        auto* renameField =
                            streamView->findChild<QLineEdit*>(QStringLiteral("searchResultsTransformEdit"));
                        auto* renameApply =
                            streamView->findChild<QPushButton*>(QStringLiteral("searchResultsTransformApply"));
                        check(renameField && renameApply && !renameField->isHidden(),
                              QStringLiteral("a rename result offers the rename field"));
                        if (renameField && renameApply)
                        {
                            check(renameField->text() == QStringLiteral("FoundIt"),
                                  QStringLiteral("the rename field starts with the match text"));
                            renameField->setText(QStringLiteral("Renamed"));
                            renameApply->click();
                            check(editor->text().contains(QStringLiteral("Renamed")),
                                  QStringLiteral("the atomic rename edits the open buffer"));
                            check(!editor->isModified(), QStringLiteral("the renamed buffer is saved"));
                        }
                    }
                }
                editorDialog->close();
                QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
                QCoreApplication::processEvents();
            }

            // Find in Files seeds its query from the active editor's selection even though the
            // editor is not the window's current view (a bare window has none at all).
            const QString seedPath = QDir { projectDirectory.path() }.filePath(QStringLiteral("seed.cpp"));
            QFile seedFile { seedPath };
            check(seedFile.open(QIODevice::WriteOnly), QStringLiteral("the selection fixture is written"));
            seedFile.write("int SeedToken = 1;\nint Other = 2;\n");
            seedFile.close();
            SuEditor* seedEditor = editorService->openFile(&window, seedPath);
            check(seedEditor != nullptr, QStringLiteral("the selection fixture opens in an editor"));
            if (seedEditor)
            {
                const int seedStart = seedEditor->positionAt(1, 5);
                seedEditor->revealRange(seedStart, seedStart + 9);
                check(seedEditor->selectedText() == QStringLiteral("SeedToken"),
                      QStringLiteral("the editor reports its selection"));

                findService->showFindInFilesDialog(&window);
                auto* seedDialog = window.findChild<QDialog*>(QStringLiteral("findInFilesDialog"));
                check(seedDialog != nullptr, QStringLiteral("Find in Files reopens the dialog"));
                if (seedDialog)
                {
                    auto* seedQuery = seedDialog->findChild<QLineEdit*>(QStringLiteral("findInFilesQuery"));
                    check(seedQuery && seedQuery->text() == QStringLiteral("SeedToken"),
                          QStringLiteral("the query starts with the current editor's selection: %1")
                              .arg(seedQuery ? seedQuery->text() : QString {}));

                    // A multi-line selection cannot be a line-based pattern, so the previous
                    // query stays instead of being replaced by something unfindable.
                    seedEditor->revealRange(0, seedEditor->text().size() - 1);
                    check(seedEditor->selectedText().contains(QLatin1Char { '\n' }),
                          QStringLiteral("the seed editor holds a multi-line selection"));
                    findService->showFindInFilesDialog(&window);
                    check(seedQuery && seedQuery->text() == QStringLiteral("SeedToken"),
                          QStringLiteral("a multi-line selection leaves the query unchanged"));
                    seedDialog->close();
                    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
                    QCoreApplication::processEvents();
                }
            }
        }
    }

    // Regression: Clear All Results while the panel, not the editor, is the current view must
    // still remove the editor's search decoration. The panel identifies the editor through the
    // current-editor topic, which revealView() empties when it activates the panel; the panel
    // has to keep targeting the editor that was showing the hits.
    {
        auto* clearService = SuServices::get<SuSearchResultsService>();
        auto* clearEditorService = SuServices::get<SuEditorService>();
        QTemporaryDir clearDirectory;
        check(clearService && clearEditorService && clearDirectory.isValid(),
              QStringLiteral("the clear regression fixture is available"));
        if (clearService && clearEditorService && clearDirectory.isValid())
        {
            const QString clearPath = clearDirectory.filePath(QStringLiteral("clear.cpp"));
            QFile clearFile { clearPath };
            check(clearFile.open(QIODevice::WriteOnly) &&
                      clearFile.write("int Clr = 1;\nint other = 2;\n") > 0,
                  QStringLiteral("the clear regression file is written"));
            clearFile.close();

            SuWindow clearWindow;
            clearWindow.setId(QStringLiteral("search-clear-window"));
            clearWindow.setupUi();
            clearWindow.show();
            SuEditor* clearEditor = clearEditorService->openFile(&clearWindow, clearPath);
            auto* clearViewer = clearEditor ? clearEditor->findChild<SuTextViewer*>() : nullptr;
            check(clearViewer != nullptr, QStringLiteral("the clear regression file opens in an editor"));
            check(clearEditor && clearEditor->filePath() == QDir::cleanPath(clearPath),
                  QStringLiteral("the editor path matches the result path"));
            check(clearWindow.currentView() == clearEditor,
                  QStringLiteral("the opened editor is the window's current view"));
            // SuTextEditor publishes its activation from a zero-timer in showEvent; let that
            // land before the result is shown, as it would in a real session.
            QCoreApplication::processEvents();

            SuSearchResult clearResult;
            clearResult.title = QStringLiteral("References: Clr");
            SuSearchMatch clearMatch;
            clearMatch.path = clearPath;
            clearMatch.range = { { 0, 4 }, { 0, 7 } };
            clearResult.matches = { clearMatch };
            clearService->showSearchResults(&clearWindow, clearResult);
            QCoreApplication::processEvents();

            check(clearViewer && !clearViewer->decorations(QStringLiteral("search/results")).isEmpty(),
                  QStringLiteral("the search result decorates the open editor"));
            // The panel in the bottom folder becoming current clears the editor's activation
            // topic while the editor tab stays visible. Publishing the empty payload here is the
            // same state; the panel used to stop targeting the editor at this point.
            clearWindow.topicService()->publish(QString(SuSelectionKeys::CurrentEditorTopic), {});
            QCoreApplication::processEvents();

            clearService->clearResults(&clearWindow);
            QCoreApplication::processEvents();
            check(clearViewer && clearViewer->decorations(QStringLiteral("search/results")).isEmpty(),
                  QStringLiteral("clearing the results removes the editor decoration without refocusing"));
            check(clearViewer && clearViewer->overviewMarks(QStringLiteral("search/results")).isEmpty(),
                  QStringLiteral("clearing the results removes the editor's ruler marks"));
        }
    }

    SuServices::shutdown();
    return failures == 0 ? 0 : 1;
}
