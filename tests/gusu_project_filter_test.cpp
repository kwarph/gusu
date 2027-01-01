// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// Project view hard filters: the per-view filter state, the proxy's isRowExcluded() gate, the
// view-state round trip and the dialog that edits the configuration.

#include "TestPluginPaths.h"
#include "SuProjectFilterDialog.h"
#include "SuProjectFilters.h"
#include "SuProjectManager.h"
#include "SuProjectModel.h"
#include "SuProjectProxyModel.h"
#include "SuProjectView.h"
#include "SuWorkspacePaths.h"
#include "TestProjectCreator.h"

#include <QApplication>
#include <QCheckBox>
#include <QCoreApplication>
#include <QDialog>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QKeyEvent>
#include <QLineEdit>
#include <QMenu>
#include <QListWidget>
#include <QPushButton>
#include <QTemporaryDir>
#include <QTimer>
#include <QToolBar>
#include <QTreeView>
#include <QTextStream>

#include <QcwPluginLoader.h>
#include <QcwTabListWidget.h>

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

QStringList visibleNames(const QAbstractItemModel& model, const QModelIndex& parent = {})
{
    QStringList names;
    for (int row = 0; row < model.rowCount(parent); ++row)
    {
        names.append(model.index(row, 0, parent).data(Qt::DisplayRole).toString());
    }
    return names;
}

QModelIndex sourceRootFor(const SuProjectModel& model, const QString& name)
{
    for (int row = 0; row < model.rowCount(); ++row)
    {
        const QModelIndex index = model.index(row, 0);
        if (index.data(Qt::DisplayRole).toString() == name)
        {
            return index;
        }
    }
    return {};
}

} // namespace

int main(int argc, char** argv)
{
    QApplication app { argc, argv };
    QCoreApplication::setApplicationName(QStringLiteral("gusu-project-filter-test"));
    QCoreApplication::setOrganizationName(QStringLiteral("gusu"));
    QCoreApplication::setOrganizationDomain(QStringLiteral("gusu.dev"));

    const QString pluginDirectory = QStringLiteral(GUSU_PLUGIN_DIR);
    check(loadGusuTestPlugin(pluginDirectory + QStringLiteral("/gsgenericeditor")),
          QStringLiteral("the generic editor plugin loads"));
    check(loadGusuTestPlugin(pluginDirectory + QStringLiteral("/gsyamleditor")),
          QStringLiteral("the YAML editor plugin loads"));

    const QString workspaceName = QStringLiteral("filter-test-%1").arg(QCoreApplication::applicationPid());
    QString error;
    check(SuWorkspacePaths::ensure(workspaceName, &error), QStringLiteral("workspace is created: %1").arg(error));
    check(SuProjectManager::instance()->initialize(workspaceName, &error),
          QStringLiteral("manager initializes: %1").arg(error));

    QTemporaryDir temporary;
    check(temporary.isValid(), QStringLiteral("temporary directory is available"));

    TestProjectCreator creator;
    const auto createProject = [&creator, &temporary, &error](const QString& name) -> SuProject*
    {
        SuProject* project = creator.create(name, QDir { temporary.path() }.filePath(name), &error);
        if (project)
        {
            const auto [added, addError] = SuProjectManager::instance()->add(project);
            if (!added)
            {
                error = addError;
                delete project;
                return nullptr;
            }
        }
        return project;
    };

    SuProject* openProject = createProject(QStringLiteral("filter-project"));
    SuProject* closedProject = createProject(QStringLiteral("closed-project"));
    SuProject* buildProject = createProject(QStringLiteral("build"));
    check(openProject && closedProject && buildProject, QStringLiteral("projects are created: %1").arg(error));
    if (!openProject || !closedProject || !buildProject)
    {
        return 1;
    }

    SuProjectManager::instance()->close(QStringLiteral("closed-project"));
    check(!closedProject->isOpened(), QStringLiteral("one project is closed"));

    const QString rootPath = openProject->location();
    const auto writeFile = [&rootPath](const QString& relativePath)
    {
        const QString path = QDir { rootPath }.filePath(relativePath);
        QDir {}.mkpath(QFileInfo { path }.absolutePath());
        QFile file { path };
        if (file.open(QIODevice::WriteOnly))
        {
            file.write("// fixture\n");
        }
    };
    writeFile(QStringLiteral("main.cpp"));
    writeFile(QStringLiteral("src/main.cpp"));
    writeFile(QStringLiteral("src/deep/needle.cpp"));
    writeFile(QStringLiteral("build/CMakeCache.txt"));
    writeFile(QStringLiteral("build/debug/app.o"));
    writeFile(QStringLiteral("build/debug/app"));
    // A source folder named build deep in the tree is not the project's build output.
    writeFile(QStringLiteral("core/build/main.cpp"));
    writeFile(QStringLiteral("core/build/CMakeCache.txt"));
    writeFile(QStringLiteral("Debug/CMakeCache.txt"));
    writeFile(QStringLiteral(".git/config"));
    writeFile(QStringLiteral(".clang-format"));
    writeFile(QStringLiteral(".clangd"));
    writeFile(QStringLiteral("lib/libfoo.a"));
    writeFile(QStringLiteral("logs/debug.log"));

    SuProjectFilterState state;
    check(!state.isEnabled(QStringLiteral("dotFolders")), QStringLiteral("dot folders are visible by default"));
    check(!state.isEnabled(QStringLiteral("dotFiles")), QStringLiteral("dot files are visible by default"));
    check(!state.isEnabled(QStringLiteral("buildOutput")), QStringLiteral("build output is visible by default"));
    check(!state.isEnabled(QStringLiteral("compiledArtifacts")),
          QStringLiteral("compiled artifacts are visible by default"));
    check(!state.hidesClosedProjects(), QStringLiteral("closed projects are visible by default"));
    check(!state.matchesName(QStringLiteral("build"), false) && !state.matchesName(QStringLiteral(".git"), false),
          QStringLiteral("a fresh state hides no name"));

    QHash<QString, bool> enabled = state.enabledItems();
    enabled.insert(QStringLiteral("dotFolders"), true);
    enabled.insert(QStringLiteral("dotFiles"), true);
    enabled.insert(QStringLiteral("buildOutput"), true);
    enabled.insert(QStringLiteral("compiledArtifacts"), true);
    state.apply(enabled, {});
    check(state.matchesName(QStringLiteral("build"), false), QStringLiteral("build matches the build output"));
    check(state.matchesName(QStringLiteral("Build"), false),
          QStringLiteral("hard filter matching is case-insensitive"));
    check(state.matchesName(QStringLiteral("build-release"), false),
          QStringLiteral("build-* matches a build directory variant"));
    check(state.matchesName(QStringLiteral("target"), false),
          QStringLiteral("a Cargo target directory matches the build output"));
    check(state.matchesName(QStringLiteral("Debug"), false),
          QStringLiteral("a top-level Debug build directory matches"));
    check(!state.matchesName(QStringLiteral("buildtools"), false),
          QStringLiteral("build does not match a longer name without a wildcard"));
    check(state.matchesPath(QStringLiteral("build"), QStringLiteral("build"), false),
          QStringLiteral("a top-level build directory matches"));
    check(!state.matchesPath(QStringLiteral("core/build"), QStringLiteral("build"), false),
          QStringLiteral("a nested source folder named build does not match the build-output filter"));
    check(!state.matchesPath(QStringLiteral("src/Debug"), QStringLiteral("Debug"), false),
          QStringLiteral("a nested Debug source folder does not match the build-output filter"));
    check(state.matchesName(QStringLiteral(".git"), false), QStringLiteral("a dot folder matches"));
    check(state.matchesName(QStringLiteral(".gitignore"), true),
          QStringLiteral("a dot file matches the dot-file filter"));
    check(state.matchesName(QStringLiteral("main.o"), true),
          QStringLiteral("an object file matches the artifact filter"));

    SuProjectFilterState wildcardState;
    wildcardState.apply({}, { QStringLiteral("ma?n.cpp") });
    check(wildcardState.matchesName(QStringLiteral("main.cpp"), true),
          QStringLiteral("a short custom glob matches one character"));
    check(!wildcardState.matchesName(QStringLiteral("mian.cpp"), true),
          QStringLiteral("a short custom glob does not match a transposed name"));
    check(wildcardState.matchesName(QStringLiteral("MAIN.CPP"), true),
          QStringLiteral("custom glob matching is case-insensitive"));

    SuProjectModel model;
    check(model.rowCount() == 3, QStringLiteral("the model has the three project rows"));

    SuProjectProxyModel proxy { &state, nullptr };
    proxy.setSourceModel(&model);
    proxy.setDynamicSortFilter(true);
    proxy.sort(0, Qt::AscendingOrder);

    const QModelIndex openSourceRoot = sourceRootFor(model, QStringLiteral("filter-project"));
    check(openSourceRoot.isValid(), QStringLiteral("the open project has a source row"));
    if (model.canFetchMore(openSourceRoot))
    {
        model.fetchMore(openSourceRoot);
    }

    const QModelIndex openProxyRoot = proxy.mapFromSource(openSourceRoot);
    check(openProxyRoot.isValid(), QStringLiteral("the open project row survives the hard filters"));
    const QStringList rootNames = visibleNames(proxy, proxy.mapFromSource(openSourceRoot));
    check(!rootNames.contains(QStringLiteral("build")), QStringLiteral("the build directory is hidden"));
    check(!rootNames.contains(QStringLiteral("Debug")), QStringLiteral("the Debug build directory is hidden"));
    check(!rootNames.contains(QStringLiteral(".git")), QStringLiteral("the .git directory is hidden"));
    check(!rootNames.contains(QStringLiteral(".clang-format")),
          QStringLiteral("dot files are hidden while the dot-file filter is on"));
    check(rootNames.contains(QStringLiteral("main.cpp")), QStringLiteral("a regular file stays visible"));

    const QModelIndex coreSource = model.indexForPath(QDir { rootPath }.filePath(QStringLiteral("core")));
    if (model.canFetchMore(coreSource))
    {
        model.fetchMore(coreSource);
    }
    const QModelIndex coreProxy = proxy.mapFromSource(coreSource);
    check(coreProxy.isValid(), QStringLiteral("the core source directory stays visible"));
    check(visibleNames(proxy, coreProxy).contains(QStringLiteral("build")),
          QStringLiteral("core/build is a source directory and stays visible"));

    const QModelIndex dotFilteredRoot = proxy.mapFromSource(openSourceRoot);
    check(!visibleNames(proxy, dotFilteredRoot).contains(QStringLiteral(".clang-format")),
          QStringLiteral("the dot-file filter hides .clang-format"));
    check(!visibleNames(proxy, dotFilteredRoot).contains(QStringLiteral(".clangd")),
          QStringLiteral("the dot-file filter hides .clangd too"));

    const QModelIndex libSource = model.indexForPath(QDir { rootPath }.filePath(QStringLiteral("lib")));
    if (model.canFetchMore(libSource))
    {
        model.fetchMore(libSource);
    }
    const QModelIndex libProxy = proxy.mapFromSource(libSource);
    check(libProxy.isValid() && proxy.rowCount(libProxy) == 0,
          QStringLiteral("the compiled-artifact filter hides libfoo.a"));

    state.apply(enabled, { QStringLiteral("*.log") });
    const QModelIndex logsSource = model.indexForPath(QDir { rootPath }.filePath(QStringLiteral("logs")));
    if (model.canFetchMore(logsSource))
    {
        model.fetchMore(logsSource);
    }
    check(proxy.mapFromSource(logsSource).isValid(), QStringLiteral("the logs directory itself stays visible"));
    const QModelIndex logsProxy = proxy.mapFromSource(logsSource);
    check(logsProxy.isValid() && proxy.rowCount(logsProxy) == 0, QStringLiteral("a custom name glob hides debug.log"));

    enabled.insert(QStringLiteral("closedProjects"), true);
    state.apply(enabled, { QStringLiteral("*.log") });
    const QStringList topLevel = visibleNames(proxy);
    check(!topLevel.contains(QStringLiteral("closed-project")),
          QStringLiteral("enabling the closed-project filter hides the closed project"));
    check(topLevel.contains(QStringLiteral("build")),
          QStringLiteral("a project named build is never hidden by a name filter"));
    check(topLevel.contains(QStringLiteral("filter-project")), QStringLiteral("the open project stays visible"));

    enabled.insert(QStringLiteral("closedProjects"), false);
    state.apply(enabled, { QStringLiteral("*.log") });
    check(visibleNames(proxy).contains(QStringLiteral("closed-project")),
          QStringLiteral("unchecking the closed-project filter shows the project again"));

    SuProjectFilterState fresh;
    check(!fresh.isEnabled(QStringLiteral("dotFiles")) && !fresh.isEnabled(QStringLiteral("buildOutput")) &&
              !fresh.isEnabled(QStringLiteral("dotFolders")),
          QStringLiteral("a fresh filter state hides nothing"));

    // The dialog edits a copy and returns it; toggling the widgets must not touch the live state.
    SuProjectFilterDialog dialog { state.enabledItems(), state.customPatterns() };
    check(dialog.enabledItems().value(QStringLiteral("dotFiles")),
          QStringLiteral("the dialog starts with the current flags"));
    check(dialog.customPatterns() == QStringList { QStringLiteral("*.log") },
          QStringLiteral("the dialog starts with the current custom patterns"));

    auto* edit = dialog.findChild<QLineEdit*>(QStringLiteral("projectFilterPatternEdit"));
    auto* add = dialog.findChild<QPushButton*>(QStringLiteral("projectFilterAddButton"));
    check(edit && add, QStringLiteral("the dialog exposes its custom pattern input"));
    if (edit && add)
    {
        edit->setText(QStringLiteral("*.tmp"));
        add->click();
        check(dialog.customPatterns().contains(QStringLiteral("*.tmp")),
              QStringLiteral("the Add button appends a custom pattern"));
        check(state.customPatterns() == QStringList { QStringLiteral("*.log") },
              QStringLiteral("editing the dialog does not change the live state"));
    }

    auto* list = dialog.findChild<QListWidget*>(QStringLiteral("projectFilterPatterns"));
    auto* remove = dialog.findChild<QPushButton*>(QStringLiteral("projectFilterRemoveButton"));
    check(list && remove, QStringLiteral("the dialog exposes its custom pattern list"));
    if (list && remove)
    {
        for (int row = 0; row < list->count(); ++row)
        {
            if (list->item(row)->text() == QStringLiteral("*.tmp"))
            {
                list->setCurrentRow(row);
                break;
            }
        }
        remove->click();
        check(!dialog.customPatterns().contains(QStringLiteral("*.tmp")),
              QStringLiteral("the Remove button deletes the selected pattern"));
    }

    // The view follows the same state: a filter change must not erase the expansion the user
    // opened, so unhiding brings the subtree back expanded.
    SuProjectProxyModel viewProxy { &state, nullptr };
    SuProjectView view;
    check(view.setupUi(&model, &viewProxy, false, true, true),
          QStringLiteral("the project view accepts the shared filter state"));

    QToolBar* projectToolBar = view.topRightToolBar();
    check(projectToolBar != nullptr, QStringLiteral("the project view offers a top-right toolbar"));
    QStringList toolbarTexts;
    if (projectToolBar)
    {
        for (QAction* action : projectToolBar->actions())
        {
            toolbarTexts.append(action->text());
        }
    }
    check(toolbarTexts == QStringList { QStringLiteral("Expand All"), QStringLiteral("Collapse All"),
                                        QStringLiteral("Project Filters..."), QStringLiteral("Link with Editor") },
          QStringLiteral("the toolbar carries Expand All, Collapse All, Project Filters and Link with Editor"));

    const QModelIndex srcSource = model.indexForPath(QDir { rootPath }.filePath(QStringLiteral("src")));
    if (model.canFetchMore(srcSource))
    {
        model.fetchMore(srcSource);
    }
    const QModelIndex deepSource = model.indexForPath(QDir { rootPath }.filePath(QStringLiteral("src/deep")));
    check(srcSource.isValid() && deepSource.isValid(), QStringLiteral("the nested fixtures are loaded"));
    QModelIndex srcProxy = viewProxy.mapFromSource(srcSource);
    QModelIndex deepProxy = viewProxy.mapFromSource(deepSource);
    check(srcProxy.isValid() && deepProxy.isValid(), QStringLiteral("the nested fixtures are visible"));
    view.internalView()->expand(srcProxy);
    view.internalView()->expand(deepProxy);
    check(view.internalView()->isExpanded(srcProxy) && view.internalView()->isExpanded(deepProxy),
          QStringLiteral("the user expanded the nested fixtures"));

    state.apply(enabled, { QStringLiteral("src/") });
    check(!viewProxy.mapFromSource(srcSource).isValid(), QStringLiteral("a folder-only custom pattern hides src"));
    state.apply(enabled, {});
    srcProxy = viewProxy.mapFromSource(srcSource);
    deepProxy = viewProxy.mapFromSource(deepSource);
    check(srcProxy.isValid() && deepProxy.isValid(), QStringLiteral("removing the filter shows the subtree again"));
    check(view.internalView()->isExpanded(srcProxy) && view.internalView()->isExpanded(deepProxy),
          QStringLiteral("the expansion survives a hard-filter change"));

    // The configuration lives in the view's extra state, so a recreated view restores it and a
    // second view keeps its own (nothing is shared between Project views).
    enabled = state.enabledItems();
    enabled.insert(QStringLiteral("buildOutput"), false);
    state.apply(enabled, { QStringLiteral("*.log") });
    // The project row label carries the VCS branch; change it between save and restore to
    // prove the expansion state does not depend on that label.
    model.setVcsBranch(rootPath, QStringLiteral("main"));
    QVariantMap savedState;
    view.saveExtraState(savedState);
    check(savedState.contains(QStringLiteral("projectFilters")) &&
              savedState.contains(QStringLiteral("projectFilterPatterns")),
          QStringLiteral("the view saves its filter configuration"));

    model.setVcsBranch(rootPath, QStringLiteral("feature"));
    SuProjectFilterState secondState;
    SuProjectProxyModel secondProxy { &secondState, nullptr };
    SuProjectView secondView;
    check(secondView.setupUi(&model, &secondProxy, false, true, true),
          QStringLiteral("a second project view accepts its own filter state"));
    secondView.restoreExtraState(savedState);
    const QModelIndex restoredSrc = model.indexForPath(QDir { rootPath }.filePath(QStringLiteral("src")));
    const QModelIndex restoredDeep = model.indexForPath(QDir { rootPath }.filePath(QStringLiteral("src/deep")));
    check(restoredSrc.isValid() && restoredDeep.isValid() && secondProxy.mapFromSource(restoredSrc).isValid() &&
              secondProxy.mapFromSource(restoredDeep).isValid(),
          QStringLiteral("the restored view can resolve the nested directories"));
    check(secondView.internalView()->isExpanded(secondProxy.mapFromSource(restoredSrc)) &&
              secondView.internalView()->isExpanded(secondProxy.mapFromSource(restoredDeep)),
          QStringLiteral("the expansion survives a project label (branch) change"));

    // A model rebuild drops the loaded children; the view retries the saved expansion.
    model.rebuild();
    const QModelIndex rebuiltSrcAfter = model.indexForPath(QDir { rootPath }.filePath(QStringLiteral("src")));
    const QModelIndex rebuiltDeepAfter = model.indexForPath(QDir { rootPath }.filePath(QStringLiteral("src/deep")));
    check(rebuiltSrcAfter.isValid() && rebuiltDeepAfter.isValid() &&
              secondView.internalView()->isExpanded(secondProxy.mapFromSource(rebuiltSrcAfter)) &&
              secondView.internalView()->isExpanded(secondProxy.mapFromSource(rebuiltDeepAfter)),
          QStringLiteral("the expansion is restored after a model rebuild"));

    check(secondState.isEnabled(QStringLiteral("dotFiles")) &&
              secondState.isEnabled(QStringLiteral("compiledArtifacts")) &&
              !secondState.isEnabled(QStringLiteral("buildOutput")) &&
              secondState.customPatterns() == QStringList { QStringLiteral("*.log") },
          QStringLiteral("a saved view state restores the flags and custom patterns"));

    state.apply(enabled, { QStringLiteral("*.tmp") });
    check(state.customPatterns() == QStringList { QStringLiteral("*.tmp") },
          QStringLiteral("the first view keeps its own patterns"));
    check(secondState.customPatterns() == QStringList { QStringLiteral("*.log") },
          QStringLiteral("changing one Project view's filters leaves the other view alone"));

    QAction* openInFileManager = nullptr;
    for (QAction* action : view.findChildren<QAction*>())
    {
        if (action->text() == QStringLiteral("Open in File Manager"))
        {
            openInFileManager = action;
            break;
        }
    }
    check(openInFileManager != nullptr, QStringLiteral("the context menu offers Open in File Manager"));

    QAction* openFile = nullptr;
    QMenu* openWith = nullptr;
    for (QAction* action : view.findChildren<QAction*>())
    {
        if (action->text() == QStringLiteral("Open"))
        {
            openFile = action;
        }
    }
    for (QMenu* menu : view.findChildren<QMenu*>())
    {
        if (menu->title() == QStringLiteral("Open With"))
        {
            openWith = menu;
        }
    }
    check(openFile != nullptr && openWith != nullptr, QStringLiteral("the context menu offers Open and Open With"));

    const QString mainPath = QDir { rootPath }.filePath(QStringLiteral("main.cpp"));
    const QModelIndex mainSource = model.indexForPath(mainPath);
    const QModelIndex mainProxy = viewProxy.mapFromSource(mainSource);
    check(mainProxy.isValid(), QStringLiteral("the main.cpp row is visible"));
    view.internalView()->setCurrentIndex(mainProxy);
    QCoreApplication::processEvents();
    check(openFile && openFile->isVisible() && openFile->isEnabled(), QStringLiteral("Open is enabled for a file"));
    check(openWith && openWith->menuAction()->isVisible(), QStringLiteral("Open With is visible for a file"));
    if (openWith)
    {
        openWith->popup(QPoint(0, 0));
        QCoreApplication::processEvents();
        check(!openWith->actions().isEmpty() &&
                  openWith->actions().constLast()->text() == QStringLiteral("Other..."),
              QStringLiteral("Other... is the last Open With item"));
        QStringList openWithLabels;
        for (QAction* action : openWith->actions())
        {
            openWithLabels.append(action->text());
        }
        check(openWithLabels.contains(QStringLiteral("Text Editor")) &&
                  openWithLabels.contains(QStringLiteral("System Editor")) &&
                  openWithLabels.contains(QStringLiteral("Other...")) &&
                  !openWithLabels.contains(QStringLiteral("YAML Editor")),
              QStringLiteral("Open With keeps the common choices short and puts other editors behind Other..."));
        QString activatedPath;
        QString activatedType;
        QObject::connect(&view, &SuProjectView::fileActivatedWith, &view,
                         [&](const QString& path, const QString& type)
        {
            activatedPath = path;
            activatedType = type;
        });
        QAction* otherAction = nullptr;
        for (QAction* action : openWith->actions())
        {
            if (action->text() == QStringLiteral("Other..."))
            {
                otherAction = action;
                break;
            }
        }
        check(otherAction != nullptr, QStringLiteral("Open With exposes the Other... dialog action"));
        if (otherAction)
        {
            bool dialogOpened = false;
            bool filterFound = false;
            QTimer::singleShot(0, &view, [&]()
            {
                auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
                if (!dialog)
                {
                    return;
                }
                dialogOpened = true;
                auto* list = dialog->findChild<QcwTabListWidget*>(QStringLiteral("openWithEditorList"));
                auto* filter = list ? list->findChild<QLineEdit*>(QStringLiteral("filterEdit")) : nullptr;
                filterFound = filter != nullptr;
                if (!filter)
                {
                    dialog->reject();
                    return;
                }
                filter->setText(QStringLiteral("YAML"));
                QCoreApplication::processEvents();
                QKeyEvent key { QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier };
                QApplication::sendEvent(filter, &key);
                if (dialog->isVisible())
                {
                    dialog->reject();
                }
            });
            otherAction->trigger();
            check(dialogOpened && filterFound, QStringLiteral("Other... opens the filterable editor list"));
            check(activatedPath == mainPath && activatedType == QStringLiteral("gusu.SuYamlEditor"),
                  QStringLiteral("choosing an editor in the Other... list emits the explicit editor request"));
        }
        openWith->hide();
    }

    const QModelIndex directorySource = model.indexForPath(QDir { rootPath }.filePath(QStringLiteral("src")));
    view.internalView()->setCurrentIndex(viewProxy.mapFromSource(directorySource));
    QCoreApplication::processEvents();
    check(openFile && !openFile->isVisible() && openWith && !openWith->menuAction()->isVisible(),
          QStringLiteral("Open and Open With are hidden for a directory"));

    QAction* filterAction = nullptr;
    for (QAction* action : view.findChildren<QAction*>())
    {
        if (action->text() == QStringLiteral("Project Filters..."))
        {
            filterAction = action;
            break;
        }
    }
    check(filterAction != nullptr, QStringLiteral("the context-menu filter action is named Project Filters..."));

    // The action opens the dialog with the view's live configuration. Checking build output
    // inside it must reach the view's state and its proxy.
    enabled.insert(QStringLiteral("buildOutput"), false);
    state.apply(enabled, {});
    check(!state.isEnabled(QStringLiteral("buildOutput")),
          QStringLiteral("build output starts hidden from the dialog check"));
    if (filterAction)
    {
        // The action opens a modal dialog. Poll for it instead of assuming that one trip
        // through the event loop is enough to make it the active modal widget; the watchdog
        // keeps a timing problem from turning the whole suite into a timeout.
        auto* poll = new QTimer;
        poll->setInterval(10);
        QObject::connect(poll, &QTimer::timeout, poll, [poll]()
        {
            auto* dialog = qobject_cast<SuProjectFilterDialog*>(QApplication::activeModalWidget());
            if (!dialog)
            {
                for (QWidget* widget : QApplication::topLevelWidgets())
                {
                    dialog = qobject_cast<SuProjectFilterDialog*>(widget);
                    if (dialog)
                    {
                        break;
                    }
                }
            }
            if (!dialog)
            {
                return;
            }

            poll->stop();
            poll->deleteLater();
            if (auto* check = dialog->findChild<QCheckBox*>(QStringLiteral("projectFilter_buildOutput")))
            {
                check->setChecked(true);
            }
            dialog->accept();
        });
        poll->start();

        auto* watchdog = new QTimer;
        watchdog->setSingleShot(true);
        QObject::connect(watchdog, &QTimer::timeout, watchdog, []()
        {
            if (auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget()))
            {
                dialog->reject();
            }
            else
            {
                QApplication::closeAllWindows();
            }
        });
        watchdog->start(3000);

        filterAction->trigger();
        watchdog->stop();
        watchdog->deleteLater();
        check(state.isEnabled(QStringLiteral("buildOutput")),
              QStringLiteral("the dialog applies its check-box change on accept"));
        const QModelIndex buildSource = model.indexForPath(QDir { rootPath }.filePath(QStringLiteral("build")));
        check(buildSource.isValid() && !viewProxy.mapFromSource(buildSource).isValid(),
              QStringLiteral("checking build output hides the build directory"));
    }

    QDir { temporary.path() }.removeRecursively();
    QDir { SuWorkspacePaths::pathFor(workspaceName) }.removeRecursively();

    if (failures == 0)
    {
        QTextStream { stdout } << "passed\n";
    }
    return failures == 0 ? 0 : 1;
}
