// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// Project manager lifecycle and the project tree model over a real workspace.

#include "SuProjectManager.h"
#include "SuProjectModel.h"
#include "SuProjectProxyModel.h"
#include "SuProjectView.h"
#include "SuWorkspacePaths.h"
#include "SuIconNames.h"
#include "SuIcons.h"
#include "TestProjectCreator.h"

#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QCoreApplication>
#include <QcwPluginManager.h>
#include <QDir>
#include <QEvent>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QIcon>
#include <QImage>
#include <QItemSelectionModel>
#include <QKeyEvent>
#include <QMessageBox>
#include <QMenu>
#include <QSortFilterProxyModel>
#include <QTreeView>
#include <QTemporaryDir>
#include <QTextStream>
#include <QThread>
#include <QTimer>
#include <QTranslator>

#include <chrono>
#include <utility>

namespace
{

int failures = 0;

QImage iconImage(const QModelIndex& index)
{
    return index.data(Qt::DecorationRole).value<QIcon>().pixmap(16, 16).toImage();
}

QImage iconImage(const QIcon& icon)
{
    return icon.pixmap(16, 16).toImage();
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

class CountingProjectProxy : public SuProjectProxyModel
{
public:
    explicit CountingProjectProxy(QObject* parent = nullptr) :
        SuProjectProxyModel { parent }
    {
    }

    mutable int excludedCalls { 0 };

protected:
    bool isRowExcluded(const QModelIndex& sourceIndex) const override
    {
        ++excludedCalls;
        return SuProjectProxyModel::isRowExcluded(sourceIndex);
    }
};

} // namespace

int main(int argc, char** argv)
{
    QApplication app { argc, argv };
    QCoreApplication::setApplicationName(QStringLiteral("gusu-project-manager-test"));
    QCoreApplication::setOrganizationName(QStringLiteral("gusu"));
    QCoreApplication::setOrganizationDomain(QStringLiteral("gusu.dev"));

    const QString workspaceName = QStringLiteral("manager-test-%1").arg(QCoreApplication::applicationPid());
    QString error;
    check(SuWorkspacePaths::ensure(workspaceName, &error), QStringLiteral("workspace is created: %1").arg(error));

    TestProjectCreator creator;
    check(QcwPluginManager::instance()->registerPlugin(&creator), QStringLiteral("test project creator is registered"));
    check(SuProjectManager::instance()->initialize(workspaceName, &error),
          QStringLiteral("manager initializes: %1").arg(error));

    int added = 0;
    int removed = 0;
    int closed = 0;
    int opened = 0;
    int renamed = 0;
    QObject::connect(SuProjectManager::instance(), &SuProjectManager::projectAdded, [&added](const QString&)
    {
        ++added;
    });
    QObject::connect(SuProjectManager::instance(), &SuProjectManager::projectRemoved, [&removed](const QString&)
    {
        ++removed;
    });
    QObject::connect(SuProjectManager::instance(), &SuProjectManager::projectClosed, [&closed](const QString&)
    {
        ++closed;
    });
    QObject::connect(SuProjectManager::instance(), &SuProjectManager::projectOpened, [&opened](const QString&)
    {
        ++opened;
    });
    QObject::connect(SuProjectManager::instance(), &SuProjectManager::projectRenamed,
                     [&renamed](const QString&, const QString&)
    {
        ++renamed;
    });

    QTemporaryDir temporary;
    check(temporary.isValid(), QStringLiteral("temporary directory is available"));
    const QString location = QDir { temporary.path() }.filePath(QStringLiteral("project"));
    SuProject* project = creator.create(QStringLiteral("project"), location, &error);
    check(project != nullptr, QStringLiteral("project is created: %1").arg(error));
    if (!project)
    {
        return 1;
    }

    const auto [addOk, addError] = SuProjectManager::instance()->add(project);
    check(addOk, QStringLiteral("project is added: %1").arg(addError));
    check(added == 1, QStringLiteral("projectAdded is emitted"));
    check(SuProjectManager::instance()->exists(QStringLiteral("project")), QStringLiteral("project is known by name"));
    check(SuProjectManager::instance()->isLocationUsed(project->location()),
          QStringLiteral("project location is registered"));
    check(SuProjectManager::instance()->allProjects().size() == 1, QStringLiteral("one project is tracked"));

    const QString sourcePath = QDir { project->location() }.filePath(QStringLiteral("src/main.cpp"));
    check(SuProjectManager::instance()->containingProject(sourcePath) == project,
          QStringLiteral("a path inside the project resolves to it"));
    check(SuProjectManager::instance()->containingProject(project->location()) == project,
          QStringLiteral("the project root itself resolves to the project"));
    check(SuProjectManager::instance()->containingProject(temporary.path() + QStringLiteral("/other/a.cpp")) == nullptr,
          QStringLiteral("a path outside every project resolves to no project"));
    check(SuProjectManager::instance()->displayPathFor(sourcePath) == QStringLiteral("project/src/main.cpp"),
          QStringLiteral("a project path is shown as project/relative"));
    const QString outsidePath = temporary.path() + QStringLiteral("/other/a.cpp");
    check(SuProjectManager::instance()->displayPathFor(outsidePath) == outsidePath,
          QStringLiteral("a path outside every project keeps its absolute form"));

    SuProject* tracked = SuProjectManager::instance()->getByName(QStringLiteral("project"));
    check(tracked != nullptr, QStringLiteral("project is retrievable"));
    if (!tracked)
    {
        return 1;
    }

    SuProjectManager::instance()->close(QStringLiteral("project"));
    check(!tracked->isOpened() && closed == 1, QStringLiteral("close updates the opened flag and emits"));
    SuProjectManager::instance()->open(QStringLiteral("project"));
    check(tracked->isOpened() && opened == 1, QStringLiteral("open updates the opened flag and emits"));

    const QString oldLocation = tracked->location();
    check(SuProjectManager::instance()->rename(QStringLiteral("renamed"), QStringLiteral("project"), &error),
          QStringLiteral("project is renamed: %1").arg(error));
    check(renamed == 1, QStringLiteral("projectRenamed is emitted"));
    tracked = SuProjectManager::instance()->getByName(QStringLiteral("renamed"));
    check(tracked != nullptr && tracked->name() == QStringLiteral("renamed"),
          QStringLiteral("renamed project is tracked under the new name"));
    const QString renamedLocation = QDir { temporary.path() }.filePath(QStringLiteral("renamed"));
    check(tracked &&
              QFileInfo { tracked->location() }.absoluteFilePath() == QFileInfo { renamedLocation }.absoluteFilePath(),
          QStringLiteral("rename moves the project directory"));
    check(!QFileInfo { oldLocation }.exists() && QFileInfo { renamedLocation }.isDir(),
          QStringLiteral("old directory is gone and new directory exists"));

    QFile sourceFile { QDir { tracked->location() }.filePath(QStringLiteral("main.cpp")) };
    check(sourceFile.open(QIODevice::WriteOnly), QStringLiteral("project file is created"));
    sourceFile.write("int main() {}\n");
    sourceFile.close();
    check(QDir { tracked->location() }.mkpath(QStringLiteral("src")), QStringLiteral("a subdirectory is created"));

    // The project view plugin creator owns the model and shares it with every view it creates;
    // a view never constructs one itself.
    SuProjectModel model;
    check(model.rowCount() == 1, QStringLiteral("model shows the open project"));
    check(model.index(0, 0).data().toString() == QStringLiteral("renamed"),
          QStringLiteral("root row is the project name"));

    const QModelIndex root = model.index(0, 0);
    if (model.canFetchMore(root))
    {
        model.fetchMore(root);
    }
    check(model.rowCount(root) > 0, QStringLiteral("expanding the project loads its entries"));
    const QModelIndex mainIndex = model.indexForPath(QDir { tracked->location() }.filePath(QStringLiteral("main.cpp")));
    check(mainIndex.isValid(), QStringLiteral("indexForPath finds a loaded file"));

    // The project row is the empty relative path; only that row gets the project icon, while a
    // subdirectory and a file keep their own icons.
    const QImage projectIcon = iconImage(SuIcons::icon(SuIconNames::RootFolderOpened));
    const QImage folderIcon = iconImage(SuIcons::icon(SuIconNames::Folder));
    const QImage fileIcon = iconImage(SuIcons::icon(SuIconNames::File));
    check(!projectIcon.isNull() && !folderIcon.isNull() && !fileIcon.isNull(),
          QStringLiteral("the project tree icons are available"));
    check(projectIcon != folderIcon, QStringLiteral("the project icon differs from the folder icon"));
    check(iconImage(root) == projectIcon, QStringLiteral("the project row uses the project icon"));
    const QModelIndex srcIndex = model.indexForPath(QDir { tracked->location() }.filePath(QStringLiteral("src")));
    check(srcIndex.isValid() && iconImage(srcIndex) == folderIcon,
          QStringLiteral("a subdirectory uses the folder icon"));
    check(iconImage(mainIndex) == fileIcon, QStringLiteral("a file uses the file icon"));

    // The model owns the file system watcher: a directory it has loaded reloads itself, and
    // every view of the shared tree sees the new row.
    const int entriesBefore = model.rowCount(root);
    QFile addedFile { QDir { tracked->location() }.filePath(QStringLiteral("added.cpp")) };
    check(addedFile.open(QIODevice::WriteOnly), QStringLiteral("a second project file is created"));
    addedFile.write("int added() { return 1; }\n");
    addedFile.close();

    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    while (model.rowCount(root) == entriesBefore && std::chrono::steady_clock::now() < deadline)
    {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
        QThread::msleep(10);
    }
    check(model.rowCount(root) == entriesBefore + 1,
          QStringLiteral("the model reloads a directory that changed on disk"));

    SuProjectView projectView;
    check(projectView.internalView() == nullptr, QStringLiteral("the view does not set itself up"));
    check(projectView.setupUi(&model, new SuProjectProxyModel { &projectView }, false, true, true),
          QStringLiteral("the view accepts the shared model and its own proxy"));
    check(projectView.internalView() != nullptr, QStringLiteral("project view is constructed"));
    check(!projectView.commandHandlers().isEmpty(), QStringLiteral("project view exposes command handlers"));

    // The context-menu actions are created once with the view. Switching the language must
    // relabel them in place; a stale label would otherwise survive until the view is recreated.
    const auto directAction = [&projectView](const QString& text) -> QAction*
    {
        for (QAction* action : projectView.findChildren<QAction*>(QString(), Qt::FindDirectChildrenOnly))
        {
            if (action->text() == text)
            {
                return action;
            }
        }
        return nullptr;
    };
    const char* const actionSources[] = {
        "Add Existing Files...", "Manage Project Files", "Open Project", "Close Project", "Rename...",
        "Project Info...", "Properties...",   "Remove Project from Workspace...", "Copy", "Cut", "Paste",
        "Delete", "Refresh", "Open", "New File...", "New Folder...", "New Project...", "Open in File Manager",
    };
    struct ExpectedAction
    {
        const char* source { nullptr };
        QAction* action { nullptr };
    };
    QList<ExpectedAction> expected;
    for (const char* source : actionSources)
    {
        QAction* action = directAction(QString::fromLatin1(source));
        check(action != nullptr,
              QStringLiteral("the project view owns the '%1' action").arg(QString::fromLatin1(source)));
        expected.append({ source, action });
    }
    QAction* copyAction = directAction(QStringLiteral("Copy"));
    QMenu* openWith = nullptr;
    for (QMenu* menu : projectView.findChildren<QMenu*>(QString(), Qt::FindDirectChildrenOnly))
    {
        if (menu->title() == QStringLiteral("Open With"))
        {
            openWith = menu;
            break;
        }
    }
    check(openWith != nullptr, QStringLiteral("the project view owns the Open With submenu"));

    QTranslator chinese;
    const bool chineseLoaded = chinese.load(QStringLiteral("gusu_zh_CN"), QStringLiteral(GUSU_TRANSLATIONS_DIR));
    check(chineseLoaded, QStringLiteral("the Simplified Chinese catalog loads for the project view"));
    if (chineseLoaded)
    {
        QCoreApplication::installTranslator(&chinese);
        QEvent languageChange { QEvent::LanguageChange };
        QCoreApplication::sendEvent(&projectView, &languageChange);
        QCoreApplication::processEvents();

        bool allRelabeled = true;
        for (const ExpectedAction& item : std::as_const(expected))
        {
            if (!item.action ||
                item.action->text() != QCoreApplication::translate("SuProjectView", item.source))
            {
                allRelabeled = false;
            }
        }
        check(allRelabeled, QStringLiteral("the project view action texts follow a language change"));
        check(openWith && openWith->title() == QCoreApplication::translate("SuProjectView", "Open With"),
              QStringLiteral("the Open With submenu title follows a language change"));
        check(QCoreApplication::translate("SuProjectView", "Copy") != QStringLiteral("Copy"),
              QStringLiteral("the language change actually translates a source string"));

        QCoreApplication::removeTranslator(&chinese);
        QCoreApplication::sendEvent(&projectView, &languageChange);
        QCoreApplication::processEvents();
        check(copyAction && copyAction->text() == QStringLiteral("Copy"),
              QStringLiteral("the project view returns to the source language"));
    }

    // A directory refresh (e.g. saving a file below it) must not collapse the directories the
    // user had expanded.
    const QString srcPath = QDir { tracked->location() }.filePath(QStringLiteral("src"));
    const QString deepPath = QDir { srcPath }.filePath(QStringLiteral("deep"));
    check(QDir { srcPath }.mkpath(QStringLiteral("deep")), QStringLiteral("a nested directory is created"));
    model.refreshPath(srcPath);
    QCoreApplication::processEvents();

    auto* viewProxy = qobject_cast<QSortFilterProxyModel*>(projectView.internalView()->model());
    check(viewProxy != nullptr, QStringLiteral("the view shows a proxy model"));
    const QModelIndex deepSource = model.indexForPath(deepPath);
    const QModelIndex deepProxy = viewProxy ? viewProxy->mapFromSource(deepSource) : QModelIndex {};
    check(deepProxy.isValid(), QStringLiteral("the nested directory is loaded"));
    projectView.internalView()->expand(deepProxy);
    QCoreApplication::processEvents();
    check(projectView.internalView()->isExpanded(deepProxy), QStringLiteral("the nested directory is expanded"));

    // selectedPaths() is the Find in Files "Selected resources" scope: absolute, deduplicated
    // rows from the whole selection.
    const QString mainPath = QDir { tracked->location() }.filePath(QStringLiteral("main.cpp"));
    const QModelIndex mainProxy = viewProxy ? viewProxy->mapFromSource(model.indexForPath(mainPath)) : QModelIndex {};
    if (mainProxy.isValid() && projectView.internalView()->selectionModel())
    {
        projectView.internalView()->selectionModel()->select(mainProxy, QItemSelectionModel::ClearAndSelect |
                                                                            QItemSelectionModel::Rows);
        check(projectView.selectedPaths() == QStringList { mainPath },
              QStringLiteral("selectedPaths returns the selected file"));
    }
    if (viewProxy && projectView.internalView()->selectionModel())
    {
        const QModelIndex srcProxy = viewProxy->mapFromSource(model.indexForPath(srcPath));
        if (srcProxy.isValid())
        {
            projectView.internalView()->selectionModel()->select(srcProxy, QItemSelectionModel::Select |
                                                                               QItemSelectionModel::Rows);
            const QStringList selected = projectView.selectedPaths();
            check(selected.contains(mainPath) && selected.contains(srcPath) && selected.size() == 2,
                  QStringLiteral("selectedPaths carries multiple selected resources"));
        }
    }

    // Enter opens every selected file, not only the current row; the current file stays first.
    const QString addedPath = QDir { tracked->location() }.filePath(QStringLiteral("added.cpp"));
    const QModelIndex addedProxy =
        viewProxy ? viewProxy->mapFromSource(model.indexForPath(addedPath)) : QModelIndex {};
    if (viewProxy && addedProxy.isValid() && projectView.internalView()->selectionModel())
    {
        QStringList activated;
        const QMetaObject::Connection connection =
            QObject::connect(&projectView, &SuProjectView::fileActivated, [&activated](const QString& path)
        {
            activated.append(path);
        });
        QItemSelectionModel* selection = projectView.internalView()->selectionModel();
        selection->select(mainProxy, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
        selection->select(addedProxy, QItemSelectionModel::Select | QItemSelectionModel::Rows);
        selection->setCurrentIndex(mainProxy, QItemSelectionModel::NoUpdate);
        QKeyEvent enter { QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier };
        QApplication::sendEvent(projectView.internalView(), &enter);
        QObject::disconnect(connection);
        check(activated.size() == 2 && activated.constFirst() == mainPath && activated.constLast() == addedPath,
              QStringLiteral("Enter opens all selected files with the current row first"));
    }

    // A directory refresh is scoped: views restore only the subtree that was replaced, not every
    // expanded row in a large tree (an Expand All tree can hold tens of thousands of entries).
    QString refreshedDirectory;
    int refreshedSignals = 0;
    int rebuildSignals = 0;
    const auto refreshConnection =
        QObject::connect(&model, &SuProjectModel::directoryRefreshed, [&](const QString& directory)
    {
        ++refreshedSignals;
        refreshedDirectory = directory;
    });
    const auto rebuildConnection = QObject::connect(&model, &SuProjectModel::rebuilt, [&]()
    {
        ++rebuildSignals;
    });
    model.refreshPath(srcPath);
    QCoreApplication::processEvents();
    QObject::disconnect(refreshConnection);
    QObject::disconnect(rebuildConnection);
    check(refreshedSignals == 1 && refreshedDirectory == QDir::cleanPath(srcPath),
          QStringLiteral("a directory refresh names the replaced directory"));
    check(rebuildSignals == 0, QStringLiteral("a directory refresh does not claim the whole tree was rebuilt"));
    check(projectView.internalView()->isExpanded(viewProxy ? viewProxy->mapFromSource(model.indexForPath(deepPath)) :
                                                             QModelIndex {}),
          QStringLiteral("a directory refresh keeps the expanded subtree"));

    model.rebuild();
    QCoreApplication::processEvents();
    check(projectView.internalView()->isExpanded(viewProxy ? viewProxy->mapFromSource(model.indexForPath(deepPath)) :
                                                             QModelIndex {}),
          QStringLiteral("a full rebuild keeps the expanded subtree (add/remove project)"));

    // The file system watcher runs through the same refresh; it must not expand or collapse
    // anything beyond keeping the user's expanded directories open.
    const auto waitForPath = [&model](const QString& path)
    {
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
        while (!model.indexForPath(path).isValid() && std::chrono::steady_clock::now() < deadline)
        {
            QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
            QThread::msleep(10);
        }
        return model.indexForPath(path);
    };

    const QString watchedChild = QDir { deepPath }.filePath(QStringLiteral("watched.txt"));
    QFile watched { watchedChild };
    check(watched.open(QIODevice::WriteOnly), QStringLiteral("a file is created below the expanded directory"));
    watched.write("watched\n");
    watched.close();
    check(waitForPath(watchedChild).isValid(), QStringLiteral("the watcher reloads the expanded directory"));
    check(projectView.internalView()->isExpanded(viewProxy->mapFromSource(model.indexForPath(deepPath))),
          QStringLiteral("a watcher refresh keeps an expanded directory expanded"));

    // Collapsing a parent is a user decision; the watcher must not expand it again.
    projectView.internalView()->collapse(viewProxy->mapFromSource(model.indexForPath(srcPath)));
    const QString watchedSibling = QDir { srcPath }.filePath(QStringLiteral("watched-sibling.txt"));
    QFile sibling { watchedSibling };
    check(sibling.open(QIODevice::WriteOnly), QStringLiteral("a file is created below a collapsed directory"));
    sibling.write("sibling\n");
    sibling.close();
    check(waitForPath(watchedSibling).isValid(), QStringLiteral("the watcher reloads the collapsed directory"));
    check(!projectView.internalView()->isExpanded(viewProxy->mapFromSource(model.indexForPath(srcPath))),
          QStringLiteral("a watcher refresh does not expand a collapsed directory"));

    // A sustained burst must refresh once after the notifications go quiet, not on a fixed
    // 100 ms cadence while the burst is still running. Emitting the watcher signal directly
    // controls the timing while exercising the same model handler.
    auto* watcher = model.findChild<QFileSystemWatcher*>();
    check(watcher != nullptr, QStringLiteral("the project model owns a file system watcher"));
    auto* refreshTimer = model.findChild<QTimer*>();
    check(refreshTimer != nullptr && refreshTimer->isSingleShot(),
          QStringLiteral("the project model owns the directory refresh timer"));
    if (watcher && refreshTimer)
    {
        // Use a path that no real filesystem operation above touched: macOS FSEvents can
        // deliver delayed or duplicate notifications for deepPath, which would make the
        // manually timed burst nondeterministic. Let pending notifications drain first.
        QCoreApplication::processEvents();
        QThread::msleep(300);
        QCoreApplication::processEvents();
        // Slow runners can spend more than the production 100 ms debounce inside
        // processEvents(); widen the timer while checking that a sustained burst coalesces.
        const int savedInterval = refreshTimer->interval();
        refreshTimer->setInterval(1000);
        const QString burstPath = QDir { deepPath }.filePath(QStringLiteral("burst-target"));

        int watchedRefreshes = 0;
        const auto watchedConnection = QObject::connect(&model, &SuProjectModel::watchedDirectoryChanged, &model,
                                                        [&watchedRefreshes, &burstPath](const QString& path)
        {
            if (path == burstPath)
            {
                ++watchedRefreshes;
            }
        });
        for (int index = 0; index < 5; ++index)
        {
            QMetaObject::invokeMethod(watcher, "directoryChanged", Qt::DirectConnection, Q_ARG(QString, burstPath));
            QCoreApplication::processEvents();
            QThread::msleep(20);
            QCoreApplication::processEvents();
        }
        QThread::msleep(1200);
        QCoreApplication::processEvents();
        QObject::disconnect(watchedConnection);
        refreshTimer->setInterval(savedInterval);
        check(watchedRefreshes == 1, QStringLiteral("a watcher burst refreshes once after the notifications go quiet"));
    }

    // A batch that refreshes several directories must not rebuild the dynamic filter cache
    // once per directory. The counting proxy samples the gate before each directory refresh;
    // any cache rebuild for the previous directory would show up as a nonzero sample.
    if (watcher)
    {
        CountingProjectProxy filterProxy;
        filterProxy.setSourceModel(&model);
        filterProxy.setFilterText(QStringLiteral("yaml"));
        check(filterProxy.excludedCalls > 0, QStringLiteral("the dynamic filter cache is active before the burst"));
        filterProxy.excludedCalls = 0;

        int batchStarts = 0;
        int batchFinishes = 0;
        int batchDirectories = 0;
        QList<int> excludedMidBatch;
        const auto batchStartConnection =
            QObject::connect(&model, &SuProjectModel::directoryRefreshBatchStarted, &model, [&batchStarts]()
        {
            ++batchStarts;
        });
        const auto batchFinishConnection =
            QObject::connect(&model, &SuProjectModel::directoryRefreshBatchFinished, &model, [&batchFinishes]()
        {
            ++batchFinishes;
        });
        const auto sampleConnection = QObject::connect(
            &model, &SuProjectModel::watchedDirectoryChanged, &model,
            [&srcPath, &deepPath, &filterProxy, &batchDirectories, &excludedMidBatch](const QString& path)
        {
            if (path == srcPath || path == deepPath)
            {
                ++batchDirectories;
                excludedMidBatch.append(filterProxy.excludedCalls);
            }
        });
        QMetaObject::invokeMethod(watcher, "directoryChanged", Qt::DirectConnection, Q_ARG(QString, srcPath));
        QMetaObject::invokeMethod(watcher, "directoryChanged", Qt::DirectConnection, Q_ARG(QString, deepPath));
        QCoreApplication::processEvents();
        QThread::msleep(250);
        QCoreApplication::processEvents();
        QObject::disconnect(sampleConnection);
        QObject::disconnect(batchStartConnection);
        QObject::disconnect(batchFinishConnection);

        bool rebuiltPerDirectory = false;
        for (int calls : std::as_const(excludedMidBatch))
        {
            rebuiltPerDirectory = rebuiltPerDirectory || calls != 0;
        }
        check(batchStarts == 1 && batchFinishes == 1, QStringLiteral("the watcher burst is one refresh batch"));
        check(batchDirectories == 2, QStringLiteral("the batch refreshes both queued directories"));
        check(!rebuiltPerDirectory,
              QStringLiteral("the watcher batch does not rebuild the dynamic filter cache per directory"));
        check(filterProxy.excludedCalls > 0, QStringLiteral("the batch ends with a dynamic filter rebuild"));
    }

    // Every view sorts and filters through its own proxy, but all of them show the one model.
    SuProjectView secondView;
    check(secondView.setupUi(&model, new SuProjectProxyModel { &secondView }, false, true, true),
          QStringLiteral("a second view accepts the same shared model"));
    const auto* firstProxy = qobject_cast<const QSortFilterProxyModel*>(projectView.internalView()->model());
    const auto* secondProxy = qobject_cast<const QSortFilterProxyModel*>(secondView.internalView()->model());
    check(firstProxy && secondProxy && firstProxy != secondProxy,
          QStringLiteral("each view gets its own proxy instance"));
    check(firstProxy && secondProxy && firstProxy->sourceModel() == &model && secondProxy->sourceModel() == &model,
          QStringLiteral("both views show the same project tree"));

    // Delete works on the whole selection, not only the current row.
    const QString onePath = QDir { tracked->location() }.filePath(QStringLiteral("one.txt"));
    const QString twoPath = QDir { tracked->location() }.filePath(QStringLiteral("two.txt"));
    QFile one { onePath };
    QFile two { twoPath };
    check(one.open(QIODevice::WriteOnly) && two.open(QIODevice::WriteOnly),
          QStringLiteral("the delete fixtures are written"));
    one.close();
    two.close();
    model.refreshPath(tracked->location());
    QCoreApplication::processEvents();

    auto* deleteProxy = qobject_cast<QSortFilterProxyModel*>(projectView.internalView()->model());
    const QModelIndex oneIndex = deleteProxy->mapFromSource(model.indexForPath(onePath));
    const QModelIndex twoIndex = deleteProxy->mapFromSource(model.indexForPath(twoPath));
    check(oneIndex.isValid() && twoIndex.isValid(), QStringLiteral("both files are visible"));
    auto* selectionModel = projectView.internalView()->selectionModel();
    selectionModel->select(oneIndex, QItemSelectionModel::Select | QItemSelectionModel::Rows);
    selectionModel->select(twoIndex, QItemSelectionModel::Select | QItemSelectionModel::Rows);
    QAction* deleteAction = nullptr;
    for (QAction* action : projectView.findChildren<QAction*>())
    {
        if (action->text() == QStringLiteral("Delete"))
        {
            deleteAction = action;
            break;
        }
    }
    check(deleteAction != nullptr && deleteAction->isEnabled(),
          QStringLiteral("Delete is enabled for a multi-selection"));

    QTimer::singleShot(0, []()
    {
        if (auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget()))
        {
            if (auto* yes = box->button(QMessageBox::Yes))
            {
                yes->click();
            }
        }
    });
    if (deleteAction)
    {
        deleteAction->trigger();
    }
    check(!QFileInfo::exists(onePath) && !QFileInfo::exists(twoPath),
          QStringLiteral("Delete removes every selected file"));

    check(SuProjectManager::instance()->remove(QStringLiteral("renamed"), false, &error),
          QStringLiteral("project is removed: %1").arg(error));
    check(removed == 1, QStringLiteral("projectRemoved is emitted"));
    check(!SuProjectManager::instance()->exists(QStringLiteral("renamed")),
          QStringLiteral("removed project is forgotten"));
    check(QFileInfo { renamedLocation }.isDir(), QStringLiteral("remove without deleteDirectory keeps the directory"));

    QcwPluginManager::instance()->removePlugin(QStringLiteral("gusu.TestProject"));
    QDir { temporary.path() }.removeRecursively();
    QDir { SuWorkspacePaths::pathFor(workspaceName) }.removeRecursively();

    if (failures == 0)
    {
        QTextStream { stdout } << "passed\n";
    }
    return failures == 0 ? 0 : 1;
}
