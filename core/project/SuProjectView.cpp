// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuProjectView.h"

#include "SuProjectPreferences.h"

#include "SuFileTypeRegistry.h"

#include "SuProject.h"
#include "SuProjectCreatingDialog.h"
#include "SuProjectItem.h"
#include "SuProjectItemDelegate.h"
#include "SuProjectManager.h"
#include "SuProjectBuildFileSync.h"
#include "SuProjectIncludeSync.h"
#include "SuProjectFileOperations.h"
#include "SuProjectFilterDialog.h"
#include "SuProjectFilters.h"
#include "SuProjectModel.h"
#include "SuProjectModelTypes.h"
#include "SuProjectProxyModel.h"
#include "SuPathChangeSink.h"
#include "SuSelectionKeys.h"
#include "SuWindowActionIds.h"
#include "SuIconNames.h"
#include "SuIcons.h"
#include "SuIcons.h"
#include "SuToolBar.h"

#include <QcwLambdaCommandHandler.h>
#include <QcwPluginManager.h>
#include <QcwTabListWidget.h>
#include <QcwViewCreator.h>
#include <QcwSettings.h>
#include <QcwTreeProxyModel.h>
#include <QcwWindow.h>
#include <QcwWindowActionIds.h>

#include <QAbstractItemView>
#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDesktopServices>
#include <QFileDialog>
#include <QDir>
#include <QPointer>
#include <QSet>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFile>
#include <QFileInfo>
#include <QFormLayout>
#include <QFont>
#include <QIcon>
#include <QInputDialog>
#include <QItemSelectionModel>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QMimeData>
#include <QStandardItem>
#include <QToolBar>
#include <QTreeView>
#include <QUrl>
#include <QVBoxLayout>

#include <algorithm>
#include <functional>
#include <utility>

QT_BEGIN_NAMESPACE

namespace
{

constexpr QLatin1String LinkWithEditorSetting { "gusu/projectView/linkWithEditor" };

bool loadLinkWithEditor()
{
    return QcwSettings::get().value(QString { LinkWithEditorSetting }, true).toBool();
}

void saveLinkWithEditor(bool enabled)
{
    QSettings settings = QcwSettings::get();
    settings.setValue(QString { LinkWithEditorSetting }, enabled);
}

} // namespace

class SuProjectViewPrivate
{
public:
    explicit SuProjectViewPrivate(SuProjectView* interface);

    bool setupView();
    void setupActions();
    void retranslateActions();
    void updateActionsState();
    bool eventFilter(QObject* watched, QEvent* event);

    SuProjectItem* currentItem() const;
    QString currentPath() const;
    bool currentIsFile() const;
    SuProjectItem* itemForProxyIndex(const QModelIndex& proxyIndex) const;
    SuProject* projectForItem(const SuProjectItem* item) const;
    QString targetDirectory(const SuProjectItem* item) const;
    bool checkWritable(const SuProjectItem* item) const;

    void expandProjectRoots();
    /// Restores the tracked expanded paths, optionally only those below @p directory.
    void restoreExpansion(const QString& directory = {});
    QString expandedPath(const QModelIndex& proxyIndex) const;
    void openProject(const SuProjectItem* item);
    void closeProject(const SuProjectItem* item);
    void renameSelection(const SuProjectItem* item);
    void renameProject(const SuProjectItem* item);
    void renameEntry(const SuProjectItem* item);
    void removeProject(const SuProjectItem* item);
    void finishRemoveProject(const QString& name, bool deleteDirectory, const QString& location);
    void setPathChangeSink(SuPathChangeSink* pathChangeSink);
    void setResourceSync(SuProjectBuildFileSync* sync);
    void setIncludeSync(SuProjectIncludeSync* sync);
    void showProperties(const SuProjectItem* item);
    void showProjectPreferences(const SuProjectItem* item);
    void openInFileManager(const SuProjectItem* item);
    void rebuildOpenWithMenu();
    QString editorLabel(const QString& editorType) const;
    QIcon editorIcon(const QString& editorType) const;
    QStringList openWithEditorTypes(const QString& path) const;
    void openWithOther(const QString& path, const QStringList& editorTypes);
    void editFilters();
    void followFilterState();
    void followCurrentEditor(const QVariantMap& payload);
    void revealPath(const QString& path);
    void newProject();
    void ensureNewMenu();
    void activate(const QModelIndex& proxyIndex);
    QStringList selectedFilePaths() const;

    void copySelection();
    void cutSelection();
    void paste();
    void createEntry(bool directory);
    void addExistingFiles();
    void setManagingProjectFiles(bool enabled);
    void deleteSelection();
    bool performPaste(const QString& destination, const QStringList& sources, bool move);
    void setClipboard(const QStringList& paths);
    void refreshPath(const QString& path);
    void setDropTarget(const QModelIndex& proxyIndex);

    const QHash<QString, QcwCommandHandler*>& handlers() const
    {
        return commandHandlers;
    }

    QToolBar* toolBar() const
    {
        return viewToolBar;
    }

    QString currentProjectName() const
    {
        const SuProjectItem* item = currentItem();
        return item ? item->project : QString {};
    }

private:
    SuProjectView* owner;
    SuProjectModel* model { nullptr };    // one per process, owned by the view creator
    QcwTreeProxyModel* proxy { nullptr }; // one per view, supplied by the creator
    QSet<QString> expandedPaths;
    bool expansionInitialized { false };
    bool modelMutating { false };

    QAction* actionNewProject { nullptr };
    QAction* actionRefresh { nullptr };
    QAction* actionOpenFile { nullptr };
    QMenu* openWithMenu { nullptr };
    QAction* actionOpenProject { nullptr };
    QAction* actionCloseProject { nullptr };
    QAction* actionProperties { nullptr };
    QAction* actionProjectPreferences { nullptr };
    QAction* actionRemoveProject { nullptr };
    QAction* actionRename { nullptr };
    QAction* actionCut { nullptr };
    QAction* actionCopy { nullptr };
    QAction* actionNewFile { nullptr };
    QAction* actionNewFolder { nullptr };
    QAction* actionAddExistingFiles { nullptr };
    QAction* actionManageProjectFiles { nullptr };
    QAction* actionPaste { nullptr };
    QAction* actionDelete { nullptr };
    QAction* actionLinkWithEditor { nullptr };
    QAction* actionOpenInFileManager { nullptr };

    QHash<QString, QcwCommandHandler*> commandHandlers;
    QStringList clipboardPaths;
    bool clipboardIsCut { false };

    SuPathChangeSink* sink { nullptr };
    SuProjectBuildFileSync* resourceSync { nullptr };
    SuProjectFileOperations* operations { nullptr };
    QToolBar* viewToolBar { nullptr };
    bool linkWithEditor { true };
    bool filterMutating { false };
};

// -----------------------------------------------------------------------------

SuProjectView::SuProjectView(QWidget* parent) :
    SuTreeView { parent }, impl { new SuProjectViewPrivate { this } }
{
    subscribeWindowTopic(QString(SuSelectionKeys::CurrentEditorTopic), [this](const QVariantMap& payload)
    {
        impl->followCurrentEditor(payload);
    });
}

SuProjectView::~SuProjectView()
{
    delete impl;
}

QHash<QString, QcwCommandHandler*> SuProjectView::commandHandlers() const
{
    return impl->handlers();
}

QString SuProjectView::currentPath() const
{
    return impl ? impl->currentPath() : QString {};
}

bool SuProjectView::currentIsFile() const
{
    return impl ? impl->currentIsFile() : false;
}

QString SuProjectView::currentProjectName() const
{
    return impl->currentProjectName();
}

QString SuProjectView::targetDirectory() const
{
    return impl ? impl->targetDirectory(impl->currentItem()) : QString {};
}

void SuProjectView::setPathChangeSink(SuPathChangeSink* sink)
{
    impl->setPathChangeSink(sink);
}

void SuProjectViewPrivate::setPathChangeSink(SuPathChangeSink* pathChangeSink)
{
    sink = pathChangeSink;
    operations->setPathChangeSink(pathChangeSink);
}

void SuProjectView::setResourceSync(SuProjectBuildFileSync* sync)
{
    impl->setResourceSync(sync);
}

void SuProjectViewPrivate::setResourceSync(SuProjectBuildFileSync* sync)
{
    resourceSync = sync;
    operations->setResourceSink(sync);
    updateActionsState();
}

void SuProjectViewPrivate::setIncludeSync(SuProjectIncludeSync* sync)
{
    operations->setIncludeSync(sync);
}

void SuProjectView::setIncludeSync(SuProjectIncludeSync* sync)
{
    impl->setIncludeSync(sync);
}

void SuProjectView::saveExtraState(QVariantMap& state) const
{
    SuTreeView::saveExtraState(state);

    auto* projectProxy = qobject_cast<SuProjectProxyModel*>(proxyModel());
    if (!projectProxy)
    {
        return;
    }

    auto* filters = projectProxy->filterState();
    if (!filters)
    {
        return;
    }

    QVariantMap enabled;
    const QHash<QString, bool> items = filters->enabledItems();
    for (auto it = items.constBegin(); it != items.constEnd(); ++it)
    {
        enabled.insert(it.key(), it.value());
    }
    state.insert(QStringLiteral("projectFilters"), enabled);
    state.insert(QStringLiteral("projectFilterPatterns"), filters->customPatterns());
}

void SuProjectView::restoreExtraState(const QVariantMap& state)
{
    SuTreeView::restoreExtraState(state);

    auto* projectProxy = qobject_cast<SuProjectProxyModel*>(proxyModel());
    if (!projectProxy)
    {
        return;
    }

    auto* filters = projectProxy->filterState();
    if (!filters)
    {
        return;
    }

    constexpr QLatin1String filtersKey { "projectFilters" };
    constexpr QLatin1String patternsKey { "projectFilterPatterns" };
    if (!state.contains(filtersKey))
    {
        return;
    }

    QHash<QString, bool> enabled;
    const QVariantMap stored = state.value(filtersKey).toMap();
    for (auto it = stored.constBegin(); it != stored.constEnd(); ++it)
    {
        enabled.insert(it.key(), it.value().toBool());
    }
    filters->apply(enabled, state.value(patternsKey).toStringList());
}

void SuProjectView::retranslateUi()
{
    SuTreeView::retranslateUi();

    // The base tree calls this action "Filter..."; in the Project view it edits the persistent
    // hard filters, while the filter bar above the tree is the dynamic one.
    if (QAction* filter = namedActions().value(SuTreeView::Filter))
    {
        filter->setText(tr("Project Filters..."));
        filter->setStatusTip(tr("Choose which files, folders and closed projects the Project view hides"));
    }

    impl->retranslateActions();
    // Some menu texts depend on the current selection (for example "Open Containing Folder").
    impl->updateActionsState();

    populateToolBar();
}

void SuProjectView::excludeRows()
{
    impl->editFilters();
}

QToolBar* SuProjectView::topRightToolBar() const
{
    return impl->toolBar();
}

void SuProjectView::populateToolBar()
{
    QToolBar* toolBar = impl->toolBar();
    if (!toolBar)
    {
        return;
    }

    toolBar->clear();
    const auto& actions = namedActions();
    const QLatin1String order[] { SuTreeView::ExpandAll, SuTreeView::CollapseAll, SuTreeView::Filter,
                                  SuProjectView::LinkWithEditor };
    for (const QLatin1String& key : order)
    {
        if (QAction* action = actions.value(key))
        {
            toolBar->addAction(action);
        }
    }
}

void SuProjectView::prepareExtraActions()
{
    impl->setupActions();
}

void SuProjectView::updateActionsState()
{
    SuTreeView::updateActionsState();
    impl->updateActionsState();
}

bool SuProjectView::postSetupUi()
{
    QTreeView* treeView = internalView();
    treeView->setHeaderHidden(true);
    treeView->setUniformRowHeights(true);
    treeView->setFrameShape(QFrame::NoFrame);
    treeView->setEditTriggers(QAbstractItemView::NoEditTriggers);
    treeView->setDragEnabled(true);
    treeView->setAcceptDrops(true);
    treeView->setDropIndicatorShown(true);
    treeView->setDragDropMode(QAbstractItemView::DragDrop);
    treeView->setExpandsOnDoubleClick(true);
    treeView->viewport()->installEventFilter(this);
    treeView->installEventFilter(this);
    treeView->setItemDelegate(new SuProjectItemDelegate { this });

    return impl->setupView();
}

bool SuProjectView::eventFilter(QObject* watched, QEvent* event)
{
    if (impl->eventFilter(watched, event))
    {
        return true;
    }

    return SuTreeView::eventFilter(watched, event);
}

// -----------------------------------------------------------------------------

SuProjectViewPrivate::SuProjectViewPrivate(SuProjectView* interface) :
    owner { interface }, operations { new SuProjectFileOperations { nullptr, interface } }
{
    // Renaming a project moves its whole directory; every open file below it changes path
    // without being touched, so the sink must remap them.
    viewToolBar = new SuToolBar { interface };
    viewToolBar->setObjectName(QStringLiteral("projectViewToolBar"));
    viewToolBar->setToolButtonStyle(Qt::ToolButtonIconOnly);

    QObject::connect(projectManager, &SuProjectManager::projectRelocated, owner,
                     [this](const QString& oldPath, const QString& newPath)
    {
        if (sink)
        {
            sink->pathsMoved(oldPath, newPath);
        }
    });
}

bool SuProjectViewPrivate::setupView()
{
    // The creator supplies both models through setupUi(): the project tree is the process-wide
    // SuProjectModel, while each view has its own SuProjectProxyModel for sorting and filtering.
    model = qobject_cast<SuProjectModel*>(owner->sourceModel());
    proxy = owner->proxyModel();
    if (!model || !proxy)
    {
        return false;
    }

    proxy->sort(0, Qt::AscendingOrder);
    followFilterState();

    // The model owns the rows. A rebuild or an in-place directory refresh replaces them, so the
    // view restores the directories the user had open instead of re-expanding everything.
    QObject::connect(model, &SuProjectModel::rebuilt, owner, [this]
    {
        restoreExpansion();
    });
    QObject::connect(model, &SuProjectModel::directoryRefreshed, owner, [this](const QString& directory)
    {
        // A directory refresh only replaced that directory's children. Restoring the whole
        // expansion set on every file-system tick turned a large "Expand All" tree into minutes
        // of repeated indexForPath/fetchMore calls; only its own expanded descendants collapsed.
        if (!directory.isEmpty())
        {
            restoreExpansion(directory);
        }
    });

    QTreeView* treeView = owner->internalView();
    QObject::connect(treeView, &QTreeView::doubleClicked, owner, [this](const QModelIndex& index)
    {
        activate(index);
    });

    QObject::connect(treeView, &QTreeView::expanded, owner, [this](const QModelIndex& index)
    {
        // Expand All also reports leaf files as expanded. A file can never be restored as an
        // expanded row, and recording every leaf in a large build tree multiplies the tracked
        // set by an order of magnitude.
        if (const SuProjectItem* item = itemForProxyIndex(index); item && !item->isFile)
        {
            if (const QString path = item->fullPath(); !path.isEmpty())
            {
                expandedPaths.insert(path);
            }
        }

        const QModelIndex sourceIndex = proxy->mapToSource(index);
        if (model->canFetchMore(sourceIndex))
        {
            model->fetchMore(sourceIndex);
        }
    });
    QObject::connect(treeView, &QTreeView::collapsed, owner, [this](const QModelIndex& index)
    {
        // A model refresh or a hard-filter change removes rows and the view reports the
        // vanished items as collapsed; that is not the user closing them, so keep tracking
        // them for the restore.
        if (!modelMutating && !filterMutating)
        {
            expandedPaths.remove(expandedPath(index));
        }
    });
    QObject::connect(model, &QAbstractItemModel::rowsAboutToBeRemoved, owner, [this]()
    {
        modelMutating = true;
    });

    expandProjectRoots();
    expansionInitialized = true;

    return true;
}

void SuProjectViewPrivate::editFilters()
{
    auto* projectProxy = qobject_cast<SuProjectProxyModel*>(proxy);
    if (!projectProxy)
    {
        return;
    }

    SuProjectFilterState* state = projectProxy->filterState();
    if (!state)
    {
        return;
    }

    SuProjectFilterDialog dialog { state->enabledItems(), state->customPatterns(), owner->window() };
    dialog.setWindowModality(Qt::WindowModal);
    if (dialog.exec() != QDialog::Accepted)
    {
        return;
    }

    state->apply(dialog.enabledItems(), dialog.customPatterns());
}

void SuProjectViewPrivate::followFilterState()
{
    auto* projectProxy = qobject_cast<SuProjectProxyModel*>(proxy);
    if (!projectProxy)
    {
        return;
    }

    SuProjectFilterState* state = projectProxy->filterState();
    if (!state)
    {
        return;
    }

    // Hiding rows makes QTreeView report them as collapsed. The flag keeps that report from
    // erasing the user's expanded paths; after the refilter the view restores what it can, so
    // unchecking a filter brings the subtree back open.
    QObject::connect(state, &SuProjectFilterState::aboutToChange, owner, [this]()
    {
        filterMutating = true;
    });
    QObject::connect(state, &SuProjectFilterState::changed, owner, [this]()
    {
        filterMutating = false;
        restoreExpansion();
    });
}

void SuProjectViewPrivate::followCurrentEditor(const QVariantMap& payload)
{
    if (!linkWithEditor)
    {
        return;
    }

    const QString path = payload.value(QString(SuSelectionKeys::Path)).toString();
    if (!path.isEmpty())
    {
        revealPath(path);
    }
}

void SuProjectViewPrivate::revealPath(const QString& path)
{
    if (!model || !proxy || !owner->internalView())
    {
        return;
    }

    SuProject* project = projectManager->containingProject(path);
    if (!project)
    {
        return;
    }

    const QString projectRoot = QDir::cleanPath(project->location());
    const QString relative = QDir { projectRoot }.relativeFilePath(path);
    if (relative.isEmpty() || relative == QStringLiteral("..") || relative.startsWith(QStringLiteral("../")))
    {
        return;
    }

    const QStringList parts = relative.split(QLatin1Char('/'), Qt::SkipEmptyParts);
    if (parts.isEmpty())
    {
        return;
    }

    // The model is lazy: load each directory on the way down, then map the whole chain through
    // the proxy. A hard-filtered row has no proxy index, so the link stops instead of revealing
    // a path the user asked the tree to hide.
    QModelIndex sourceIndex = model->indexForPath(projectRoot);
    if (!sourceIndex.isValid())
    {
        return;
    }

    QList<QModelIndex> sourceChain { sourceIndex };
    QString currentPath = projectRoot;
    for (const QString& part : parts)
    {
        if (model->canFetchMore(sourceIndex))
        {
            model->fetchMore(sourceIndex);
        }

        currentPath = QDir { currentPath }.filePath(part);
        const QModelIndex child = model->indexForPath(currentPath);
        if (!child.isValid())
        {
            return;
        }

        sourceIndex = child;
        sourceChain.append(child);
    }

    QList<QModelIndex> proxyChain;
    proxyChain.reserve(sourceChain.size());
    for (const QModelIndex& source : std::as_const(sourceChain))
    {
        const QModelIndex mapped = proxy->mapFromSource(source);
        if (!mapped.isValid())
        {
            return;
        }
        proxyChain.append(mapped);
    }

    QTreeView* treeView = owner->internalView();
    for (int index = 0; index < proxyChain.size() - 1; ++index)
    {
        treeView->setExpanded(proxyChain.at(index), true);
    }

    const QModelIndex target = proxyChain.last();
    treeView->selectionModel()->setCurrentIndex(target,
                                                QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
    treeView->scrollTo(target, QAbstractItemView::PositionAtCenter);
}

void SuProjectViewPrivate::setupActions()
{
    QMenu* menu = owner->contextMenu();

    // In a SuWindow the context menu exposes the very same File > New submenu, so contributed
    // New commands (and their handlers) are shared instead of duplicated.
    QcwWindow* window = owner->owningWindow();
    QMenu* newMenu = window ? window->menu(QString(SuWindowActionIds::NewMenu)) : nullptr;
    if (newMenu)
    {
        menu->addMenu(newMenu);
    }
    else
    {
        actionNewProject = new QAction { SuProjectView::tr("New Project..."), owner };
        QObject::connect(actionNewProject, &QAction::triggered, owner, [this]
        {
            newProject();
        });
        menu->addAction(actionNewProject);
        owner->namedActions().insert(SuProjectView::NewMenu, actionNewProject);
    }

    // Open / Open With sit before New. Open With is rebuilt on every show because its editor
    // candidates depend on the current path, the registry and whether the file is already open.
    actionOpenFile = new QAction { SuProjectView::tr("Open"), owner };
    QObject::connect(actionOpenFile, &QAction::triggered, owner, [this]
    {
        const QString path = currentPath();
        if (!path.isEmpty())
        {
            emit owner->fileActivated(path);
        }
    });
    openWithMenu = new QMenu { SuProjectView::tr("Open With"), owner };
    if (QAction* first = menu->actions().value(0))
    {
        menu->insertMenu(first, openWithMenu);
        menu->insertAction(openWithMenu->menuAction(), actionOpenFile);
    }
    else
    {
        menu->addAction(actionOpenFile);
        menu->addMenu(openWithMenu);
    }
    QObject::connect(openWithMenu, &QMenu::aboutToShow, owner, [this]
    {
        rebuildOpenWithMenu();
    });

    QObject::connect(menu, &QMenu::aboutToShow, owner, [this]
    {
        ensureNewMenu();
    });
    QObject::connect(menu, &QMenu::aboutToShow, owner, [this]()
    {
        emit owner->contextMenuAboutToShow(owner->contextMenu(), currentPath(), currentIsFile());
    });

    // File > New carries these commands when a window provides that submenu; the actions are
    // the handlers' bodies and, for a view without a window, the context-menu fallback.
    actionNewFile = new QAction { SuProjectView::tr("New File..."), owner };
    QObject::connect(actionNewFile, &QAction::triggered, owner, [this]
    {
        createEntry(false);
    });

    actionNewFolder = new QAction { SuProjectView::tr("New Folder..."), owner };
    QObject::connect(actionNewFolder, &QAction::triggered, owner, [this]
    {
        createEntry(true);
    });

    if (!newMenu)
    {
        menu->addAction(actionNewFile);
        menu->addAction(actionNewFolder);
    }

    // The explicit escape hatch of the build-file synchronizer: add files gusu did not see being
    // created (a file manager copy, a git checkout, a script). It stays available while automatic
    // synchronization is turned off, because the user is asking for this one edit.
    actionAddExistingFiles = new QAction { SuProjectView::tr("Add Existing Files..."), owner };
    actionAddExistingFiles->setToolTip(
        SuProjectView::tr("Add files that already exist on disk to the project's build file."));
    QObject::connect(actionAddExistingFiles, &QAction::triggered, owner, [this]
    {
        addExistingFiles();
    });
    menu->addAction(actionAddExistingFiles);

    // Per project, stored in GusuProject.ini: whether gusu may update the build file at all.
    // A project that collects its sources with file(GLOB) or its own CMake functions turns this
    // off and keeps only the explicit Add Existing Files action.
    actionManageProjectFiles = new QAction { SuProjectView::tr("Manage Project Files"), owner };
    actionManageProjectFiles->setCheckable(true);
    actionManageProjectFiles->setToolTip(
        SuProjectView::tr("Let gusu update the build file's source lists when project files are created, moved "
                          "or removed. Stored in the project settings, default on."));
    QObject::connect(actionManageProjectFiles, &QAction::triggered, owner, [this](bool checked)
    {
        setManagingProjectFiles(checked);
    });
    menu->addAction(actionManageProjectFiles);

    menu->addSeparator();

    actionOpenProject = new QAction { SuProjectView::tr("Open Project"), owner };
    QObject::connect(actionOpenProject, &QAction::triggered, owner, [this]
    {
        openProject(currentItem());
    });
    menu->addAction(actionOpenProject);
    owner->namedActions().insert(SuProjectView::OpenProjects, actionOpenProject);

    actionCloseProject = new QAction { SuProjectView::tr("Close Project"), owner };
    QObject::connect(actionCloseProject, &QAction::triggered, owner, [this]
    {
        closeProject(currentItem());
    });
    menu->addAction(actionCloseProject);
    owner->namedActions().insert(SuProjectView::CloseProjects, actionCloseProject);

    actionRename = new QAction { SuProjectView::tr("Rename..."), owner };
    actionRename->setShortcut(QKeySequence("F2"));
    // F2 also renames the symbol under the editor caret. A WindowShortcut here would be enabled
    // window-wide whenever the tree has a selection, so the editor's F2 and this one would both
    // match and Qt would drop the ambiguous shortcut, leaving F2 dead in both views. Scope the
    // tree action to its own widget (the action is installed on internalView()); the editor
    // command keeps the window scope.
    actionRename->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    QObject::connect(actionRename, &QAction::triggered, owner, [this]
    {
        renameSelection(currentItem());
    });
    menu->addAction(actionRename);
    owner->namedActions().insert(SuProjectView::Rename, actionRename);

    actionProperties = new QAction { SuProjectView::tr("Project Info..."), owner };
    QObject::connect(actionProperties, &QAction::triggered, owner, [this]
    {
        showProperties(currentItem());
    });
    menu->addAction(actionProperties);
    owner->namedActions().insert(SuProjectView::ProjectProperties, actionProperties);

    actionProjectPreferences = new QAction { SuProjectView::tr("Properties..."), owner };
    actionProjectPreferences->setEnabled(SuProjectPreferences::hasPages());
    QObject::connect(menu, &QMenu::aboutToShow, owner, [this]
    {
        if (actionProjectPreferences)
        {
            actionProjectPreferences->setEnabled(SuProjectPreferences::hasPages());
        }
    });
    QObject::connect(actionProjectPreferences, &QAction::triggered, owner, [this]
    {
        showProjectPreferences(currentItem());
    });
    menu->addAction(actionProjectPreferences);
    owner->namedActions().insert(SuProjectView::ProjectPreferences, actionProjectPreferences);

    actionRemoveProject = new QAction { SuProjectView::tr("Remove Project from Workspace..."), owner };
    QObject::connect(actionRemoveProject, &QAction::triggered, owner, [this]
    {
        removeProject(currentItem());
    });
    menu->addAction(actionRemoveProject);
    owner->namedActions().insert(SuProjectView::RemoveProject, actionRemoveProject);

    menu->addSeparator();

    actionCopy = new QAction { SuProjectView::tr("Copy"), owner };
    QObject::connect(actionCopy, &QAction::triggered, owner, [this]
    {
        copySelection();
    });
    menu->addAction(actionCopy);
    owner->namedActions().insert(SuProjectView::Copy, actionCopy);

    actionCut = new QAction { SuProjectView::tr("Cut"), owner };
    QObject::connect(actionCut, &QAction::triggered, owner, [this]
    {
        cutSelection();
    });
    menu->addAction(actionCut);
    owner->namedActions().insert(SuProjectView::Cut, actionCut);

    actionPaste = new QAction { SuProjectView::tr("Paste"), owner };
    QObject::connect(actionPaste, &QAction::triggered, owner, [this]
    {
        paste();
    });
    menu->addAction(actionPaste);
    owner->namedActions().insert(SuProjectView::Paste, actionPaste);

    actionOpenInFileManager = new QAction { SuProjectView::tr("Open in File Manager"), owner };
    actionOpenInFileManager->setIcon(SuIcons::icon(SuIconNames::FolderOpened));
    QObject::connect(actionOpenInFileManager, &QAction::triggered, owner, [this]
    {
        openInFileManager(currentItem());
    });
    menu->addAction(actionOpenInFileManager);
    owner->namedActions().insert(SuProjectView::OpenInFileManager, actionOpenInFileManager);

    actionDelete = new QAction { SuProjectView::tr("Delete"), owner };
    QObject::connect(actionDelete, &QAction::triggered, owner, [this]
    {
        deleteSelection();
    });
    menu->addAction(actionDelete);
    owner->namedActions().insert(SuProjectView::Delete, actionDelete);

    menu->addSeparator();

    actionRefresh = new QAction { SuProjectView::tr("Refresh"), owner };
    actionRefresh->setShortcuts(QKeySequence::StandardKey::Refresh);
    QObject::connect(actionRefresh, &QAction::triggered, owner, [this]
    {
        if (model)
        {
            model->rebuild();
        }
    });
    menu->addAction(actionRefresh);
    owner->namedActions().insert(SuProjectView::Refresh, actionRefresh);

    menu->addSeparator();

    actionLinkWithEditor = new QAction { owner };
    actionLinkWithEditor->setIcon(SuIcons::icon(SuIconNames::Link));
    actionLinkWithEditor->setCheckable(true);
    linkWithEditor = loadLinkWithEditor();
    actionLinkWithEditor->setChecked(linkWithEditor);
    QObject::connect(actionLinkWithEditor, &QAction::toggled, owner, [this](bool checked)
    {
        linkWithEditor = checked;
        saveLinkWithEditor(checked);
        if (checked)
        {
            followCurrentEditor(owner->currentWindowTopic(QString(SuSelectionKeys::CurrentEditorTopic)));
        }
    });
    menu->addAction(actionLinkWithEditor);
    owner->namedActions().insert(SuProjectView::LinkWithEditor, actionLinkWithEditor);

    QList<QAction*> viewActions {
        actionOpenProject,   actionCloseProject,      actionRename, actionProperties, actionProjectPreferences,
        actionRemoveProject, actionOpenInFileManager, actionCopy,   actionPaste,      actionDelete,
        actionRefresh
    };
    if (actionNewProject)
    {
        viewActions.prepend(actionNewProject);
    }
    owner->internalView()->addActions(viewActions);

    const auto addCommandHandler = [this](QLatin1String commandId, QAction* action)
    {
        auto* handler = new QcwLambdaCommandHandler { owner };
        handler->onEnabled([action]
        {
            return action->isEnabled();
        });
        handler->onExecute([action](const QVariantMap&)
        {
            if (action->isEnabled())
            {
                action->trigger();
            }
        });
        commandHandlers.insert(QString(commandId), handler);
    };

    addCommandHandler(QcwWindowActionIds::ActionCut, actionCut);
    addCommandHandler(QcwWindowActionIds::ActionCopy, actionCopy);
    addCommandHandler(QcwWindowActionIds::ActionPaste, actionPaste);
    addCommandHandler(QcwWindowActionIds::ActionDelete, actionDelete);
    addCommandHandler(QcwWindowActionIds::ActionRename, actionRename);
    addCommandHandler(SuWindowActionIds::NewFileCommand, actionNewFile);
    addCommandHandler(SuWindowActionIds::NewFolderCommand, actionNewFolder);

    updateActionsState();
}

void SuProjectViewPrivate::retranslateActions()
{
    // These QActions belong to the view rather than the window command registry, so the
    // language switch has to update their text and tool tips in place.
    const auto setText = [](QAction* action, const QString& text)
    {
        if (action)
        {
            action->setText(text);
        }
    };

    setText(actionOpenFile, SuProjectView::tr("Open"));
    if (openWithMenu)
    {
        openWithMenu->setTitle(SuProjectView::tr("Open With"));
    }
    setText(actionNewFile, SuProjectView::tr("New File..."));
    setText(actionNewFolder, SuProjectView::tr("New Folder..."));
    setText(actionNewProject, SuProjectView::tr("New Project..."));

    if (actionAddExistingFiles)
    {
        actionAddExistingFiles->setText(SuProjectView::tr("Add Existing Files..."));
        actionAddExistingFiles->setToolTip(
            SuProjectView::tr("Add files that already exist on disk to the project's build file."));
    }
    if (actionManageProjectFiles)
    {
        actionManageProjectFiles->setText(SuProjectView::tr("Manage Project Files"));
        actionManageProjectFiles->setToolTip(
            SuProjectView::tr("Let gusu update the build file's source lists when project files are created, moved "
                              "or removed. Stored in the project settings, default on."));
    }

    setText(actionOpenProject, SuProjectView::tr("Open Project"));
    setText(actionCloseProject, SuProjectView::tr("Close Project"));
    setText(actionRename, SuProjectView::tr("Rename..."));
    setText(actionProperties, SuProjectView::tr("Project Info..."));
    setText(actionProjectPreferences, SuProjectView::tr("Properties..."));
    setText(actionRemoveProject, SuProjectView::tr("Remove Project from Workspace..."));
    setText(actionCut, SuProjectView::tr("Cut"));
    setText(actionCopy, SuProjectView::tr("Copy"));
    setText(actionPaste, SuProjectView::tr("Paste"));
    setText(actionDelete, SuProjectView::tr("Delete"));
    setText(actionRefresh, SuProjectView::tr("Refresh"));

    if (actionLinkWithEditor)
    {
        actionLinkWithEditor->setText(SuProjectView::tr("Link with Editor"));
        actionLinkWithEditor->setToolTip(SuProjectView::tr("Link with Editor"));
        actionLinkWithEditor->setStatusTip(
            SuProjectView::tr("Select the current editor's file in the Project view"));
    }
}

void SuProjectViewPrivate::setManagingProjectFiles(bool enabled)
{
    if (!resourceSync)
    {
        return;
    }
    const QString path = currentPath();
    if (path.isEmpty() || !resourceSync->setManaging(path, enabled))
    {
        QMessageBox::warning(owner, SuProjectView::tr("Manage Project Files"),
                             SuProjectView::tr("The project settings could not be written."));
        updateActionsState();
    }
}

void SuProjectViewPrivate::addExistingFiles()
{
    if (!resourceSync)
    {
        return;
    }
    const QString directory = targetDirectory(currentItem());
    if (directory.isEmpty() || !QFileInfo { directory }.isDir())
    {
        return;
    }

    const QStringList files = QFileDialog::getOpenFileNames(owner, SuProjectView::tr("Add Existing Files"), directory,
                                                            resourceSync->fileDialogFilter(directory));
    if (files.isEmpty())
    {
        return;
    }

    const SuProjectBuildFileSyncResult result = resourceSync->addExistingFiles(files);
    if (result.added.isEmpty() && result.messages.isEmpty())
    {
        return;
    }

    QStringList summary;
    if (!result.added.isEmpty())
    {
        summary.append(SuProjectView::tr("Added %1 file(s) to the build file:").arg(result.added.size()));
        summary.append(QString());
        for (const QString& path : result.added)
        {
            summary.append(QDir { QFileInfo { path }.absolutePath() }.relativeFilePath(path));
        }
    }
    if (!result.messages.isEmpty())
    {
        if (!summary.isEmpty())
        {
            summary.append(QString());
        }
        summary.append(result.messages.join(QLatin1Char('\n')));
    }

    const QString text = summary.join(QLatin1Char('\n'));
    if (result.messages.isEmpty())
    {
        QMessageBox::information(owner, SuProjectView::tr("Add Existing Files"), text);
    }
    else
    {
        QMessageBox::warning(owner, SuProjectView::tr("Add Existing Files"), text);
    }
}

void SuProjectViewPrivate::updateActionsState()
{
    if (!actionRefresh)
    {
        return;
    }

    QTreeView* treeView = owner->internalView();
    const auto indexes = treeView->selectionModel()->selectedIndexes();
    SuProjectItem* item = indexes.isEmpty() ? nullptr : itemForProxyIndex(indexes.first());
    const bool hasSelection = item != nullptr;
    const bool isProjectNode = hasSelection && item->isProjectNode();
    const bool projectWritable = hasSelection && checkWritable(item);
    const bool hasPath = hasSelection && !item->isVirtualNode && !item->isProjectClosed && !item->fullPath().isEmpty();
    const QString path = hasSelection ? item->fullPath() : QString {};
    const bool entryWritable = !path.isEmpty() && QFileInfo { QFileInfo { path }.absolutePath() }.isWritable();

    if (actionNewProject)
    {
        actionNewProject->setEnabled(true);
    }
    if (actionAddExistingFiles)
    {
        actionAddExistingFiles->setVisible(resourceSync != nullptr);
        actionAddExistingFiles->setEnabled(resourceSync != nullptr && hasPath && resourceSync->isAvailableFor(path));
    }
    if (actionManageProjectFiles)
    {
        // The switch is a project property, so it only appears where the build file the service
        // understands covers the row. setChecked() does not go through triggered(), so the
        // handler never writes a setting just because the selection moved.
        const bool manageAvailable = resourceSync != nullptr && hasPath && resourceSync->isAvailableFor(path);
        actionManageProjectFiles->setVisible(manageAvailable);
        actionManageProjectFiles->setEnabled(manageAvailable);
        if (manageAvailable)
        {
            actionManageProjectFiles->setChecked(resourceSync->isManaging(path));
        }
    }
    actionRefresh->setEnabled(true);
    actionOpenProject->setVisible(isProjectNode && item->isProjectClosed);
    actionOpenProject->setEnabled(isProjectNode && item->isProjectClosed);
    actionCloseProject->setVisible(isProjectNode && !item->isProjectClosed);
    actionCloseProject->setEnabled(isProjectNode && !item->isProjectClosed);
    actionRename->setVisible(hasSelection && !item->isVirtualNode);
    actionRename->setEnabled(hasSelection && !item->isVirtualNode && (isProjectNode ? projectWritable : entryWritable));
    actionProperties->setVisible(isProjectNode);
    actionProperties->setEnabled(isProjectNode);
    actionProjectPreferences->setVisible(isProjectNode);
    actionProjectPreferences->setEnabled(isProjectNode && SuProjectPreferences::hasPages());
    actionRemoveProject->setVisible(isProjectNode);
    actionRemoveProject->setEnabled(isProjectNode);

    // Copying does not modify the tree; it stays available for read-only projects, and a
    // project node copies its directory like any other directory node. Cut and delete work on
    // every selected entry, not only the current one, so their state comes from the whole
    // selection.
    bool anyCopyable = false;
    bool anyWritablePath = false;
    QSet<QString> seenPaths;
    for (const QModelIndex& index : indexes)
    {
        SuProjectItem* selected = itemForProxyIndex(index);
        if (!selected || selected->isVirtualNode)
        {
            continue;
        }

        const QString selectedPath = selected->fullPath();
        if (selectedPath.isEmpty() || seenPaths.contains(selectedPath))
        {
            continue;
        }
        seenPaths.insert(selectedPath);

        anyCopyable = true;
        const bool writable = selected->isProjectNode() ?
                                  checkWritable(selected) :
                                  QFileInfo { QFileInfo { selectedPath }.absolutePath() }.isWritable();
        anyWritablePath = anyWritablePath || (!selected->isProjectClosed && writable);
    }

    const bool pathExists =
        hasSelection && !item->isVirtualNode && !item->fullPath().isEmpty() && QFileInfo::exists(item->fullPath());
    const bool singleFile = hasSelection && indexes.size() == 1 && item->isFile && !item->isVirtualNode;
    if (actionOpenFile)
    {
        actionOpenFile->setVisible(singleFile);
        actionOpenFile->setEnabled(singleFile && pathExists);
    }
    if (openWithMenu)
    {
        openWithMenu->menuAction()->setVisible(singleFile);
        openWithMenu->menuAction()->setEnabled(singleFile && pathExists);
    }
    actionOpenInFileManager->setVisible(hasSelection && !item->isVirtualNode);
    actionOpenInFileManager->setEnabled(pathExists);
    actionOpenInFileManager->setText(item && item->isFile ? SuProjectView::tr("Open Containing Folder") :
                                                            SuProjectView::tr("Open in File Manager"));
    actionOpenInFileManager->setStatusTip(item && item->isFile ?
                                              SuProjectView::tr("Open the folder containing the selected file") :
                                              SuProjectView::tr("Open the selected folder in the system file manager"));

    actionCopy->setEnabled(anyCopyable);
    actionCut->setEnabled(anyWritablePath);
    const bool createTarget = hasSelection && !item->isVirtualNode && !item->isProjectClosed && checkWritable(item);
    actionNewFile->setEnabled(createTarget);
    actionNewFolder->setEnabled(createTarget);
    actionDelete->setEnabled(anyWritablePath);

    const QString destination = hasPath ? targetDirectory(item) : QString {};
    const bool targetWritable = !destination.isEmpty() && QFileInfo { destination }.isWritable();
    const QMimeData* mimeData = QApplication::clipboard()->mimeData();
    const bool hasClipboard = (mimeData && mimeData->hasUrls()) || !clipboardPaths.isEmpty();
    actionPaste->setEnabled(targetWritable && hasClipboard);

    if (!hasSelection)
    {
        actionOpenProject->setVisible(false);
        actionCloseProject->setVisible(false);
        actionRename->setVisible(false);
        actionProperties->setVisible(false);
        actionRemoveProject->setVisible(false);
    }

    for (QcwCommandHandler* handler : std::as_const(commandHandlers))
    {
        handler->notifyStateChanged();
    }
}

QStringList SuProjectView::selectedPaths() const
{
    QTreeView* treeView = internalView();
    if (!impl || !treeView || !treeView->selectionModel())
    {
        return {};
    }

    QStringList paths;
    QSet<QString> seen;
    for (const QModelIndex& index : treeView->selectionModel()->selectedIndexes())
    {
        SuProjectItem* item = impl->itemForProxyIndex(index);
        if (!item || item->isVirtualNode)
        {
            continue;
        }

        const QString path = item->fullPath();
        if (path.isEmpty() || seen.contains(path))
        {
            continue;
        }
        seen.insert(path);
        paths.append(path);
    }
    return paths;
}

QString SuProjectViewPrivate::currentPath() const
{
    const SuProjectItem* item = currentItem();
    return item ? item->fullPath() : QString {};
}

bool SuProjectViewPrivate::currentIsFile() const
{
    const SuProjectItem* item = currentItem();
    return item && item->isFile;
}

SuProjectItem* SuProjectViewPrivate::currentItem() const
{
    const QTreeView* treeView = owner->internalView();
    if (!treeView || !treeView->selectionModel())
    {
        return nullptr;
    }

    const auto indexes = treeView->selectionModel()->selectedIndexes();
    return indexes.isEmpty() ? nullptr : itemForProxyIndex(indexes.first());
}

SuProjectItem* SuProjectViewPrivate::itemForProxyIndex(const QModelIndex& proxyIndex) const
{
    if (!model || !proxy || !proxyIndex.isValid())
    {
        return nullptr;
    }

    return model->itemFromIndex(proxy->mapToSource(proxyIndex));
}

SuProject* SuProjectViewPrivate::projectForItem(const SuProjectItem* item) const
{
    return item ? projectManager->getByName(item->project) : nullptr;
}

QString SuProjectViewPrivate::targetDirectory(const SuProjectItem* item) const
{
    if (!item)
    {
        return {};
    }

    if (item->isFile)
    {
        return QFileInfo { item->fullPath() }.absolutePath();
    }

    return item->fullPath();
}

bool SuProjectViewPrivate::checkWritable(const SuProjectItem* item) const
{
    const SuProject* project = projectForItem(item);
    return project && QFileInfo { project->location() }.isWritable();
}

QString SuProjectViewPrivate::expandedPath(const QModelIndex& proxyIndex) const
{
    if (const SuProjectItem* item = itemForProxyIndex(proxyIndex))
    {
        return item->fullPath();
    }

    return {};
}

void SuProjectViewPrivate::restoreExpansion(const QString& directory)
{
    if (!model || !proxy || !expansionInitialized)
    {
        return;
    }

    modelMutating = false;

    QStringList paths = expandedPaths.values();
    if (!directory.isEmpty())
    {
        const QString prefix = directory + QLatin1Char { '/' };
        paths.erase(std::remove_if(paths.begin(), paths.end(),
                                   [&directory, &prefix](const QString& path)
        {
            return path != directory && !path.startsWith(prefix);
        }),
                    paths.end());
    }
    std::sort(paths.begin(), paths.end(), [](const QString& left, const QString& right)
    {
        return left.size() < right.size();
    });

    QTreeView* treeView = owner->internalView();
    for (const QString& path : std::as_const(paths))
    {
        QModelIndex sourceIndex = model->indexForPath(path);
        if (!sourceIndex.isValid())
        {
            // A tracked directory can sit below a directory the user never expanded; load the
            // ancestors so the row can be resolved again after the model replaced its rows.
            QStringList ancestors;
            for (QString parent = QFileInfo { path }.dir().path(); !parent.isEmpty();
                 parent = QFileInfo { parent }.dir().path())
            {
                ancestors.prepend(parent);
                if (parent == QFileInfo { parent }.dir().path())
                {
                    break;
                }
            }
            for (const QString& ancestor : std::as_const(ancestors))
            {
                const QModelIndex index = model->indexForPath(ancestor);
                if (index.isValid() && model->canFetchMore(index))
                {
                    model->fetchMore(index);
                }
            }
            sourceIndex = model->indexForPath(path);
        }

        if (!sourceIndex.isValid())
        {
            continue;
        }

        // A refreshed directory keeps its own row but loses its children; loading them again
        // makes the expanded descendants resolvable below.
        if (model->canFetchMore(sourceIndex))
        {
            model->fetchMore(sourceIndex);
        }

        const QModelIndex proxyIndex = proxy->mapFromSource(sourceIndex);
        if (proxyIndex.isValid() && !treeView->isExpanded(proxyIndex))
        {
            treeView->setExpanded(proxyIndex, true);
        }
    }
}

void SuProjectViewPrivate::expandProjectRoots()
{
    if (!model || !proxy)
    {
        return;
    }

    QTreeView* treeView = owner->internalView();
    for (int row = 0; row < proxy->rowCount(); ++row)
    {
        const QModelIndex proxyIndex = proxy->index(row, 0);
        const QModelIndex sourceIndex = proxy->mapToSource(proxyIndex);
        if (const auto* item = model->itemFromIndex(sourceIndex); item && !item->isProjectClosed)
        {
            treeView->setExpanded(proxyIndex, true);
            if (model->canFetchMore(sourceIndex))
            {
                model->fetchMore(sourceIndex);
            }
        }
    }
}

void SuProjectViewPrivate::ensureNewMenu()
{
    QcwWindow* window = owner->owningWindow();
    QMenu* newMenu = window ? window->menu(QString(SuWindowActionIds::NewMenu)) : nullptr;
    if (!newMenu || !owner->contextMenu())
    {
        return;
    }

    if (actionNewProject)
    {
        owner->internalView()->removeAction(actionNewProject);
        owner->contextMenu()->removeAction(actionNewProject);
        owner->namedActions().remove(SuProjectView::NewMenu);
        actionNewProject->deleteLater();
        actionNewProject = nullptr;
    }

    if (!owner->contextMenu()->actions().contains(newMenu->menuAction()))
    {
        const auto actions = owner->contextMenu()->actions();
        if (actions.isEmpty())
        {
            owner->contextMenu()->addMenu(newMenu);
        }
        else
        {
            owner->contextMenu()->insertMenu(actions.constFirst(), newMenu);
        }
    }

    updateActionsState();
}

void SuProjectViewPrivate::newProject()
{
    SuProjectCreatingDialog dialog { owner };
    dialog.exec();
}

void SuProjectViewPrivate::openProject(const SuProjectItem* item)
{
    if (item && item->isProjectNode())
    {
        projectManager->open(item->project);
    }
}

void SuProjectViewPrivate::closeProject(const SuProjectItem* item)
{
    if (item && item->isProjectNode())
    {
        projectManager->close(item->project);
    }
}

void SuProjectViewPrivate::openInFileManager(const SuProjectItem* item)
{
    if (!item || item->isVirtualNode)
    {
        return;
    }

    const QString path = item->fullPath();
    if (path.isEmpty())
    {
        return;
    }

    // A file's useful target is the folder that contains it; a directory (including a project
    // row) opens itself.
    const QString target = item->isFile ? QFileInfo { path }.absolutePath() : path;
    if (!QFileInfo { target }.isDir())
    {
        return;
    }

    QDesktopServices::openUrl(QUrl::fromLocalFile(target));
}

QString SuProjectViewPrivate::editorLabel(const QString& editorType) const
{
    auto* registry = SuFileTypeRegistry::instance();
    if (editorType == registry->defaultEditor())
    {
        return SuProjectView::tr("Text Editor");
    }

    if (auto* creator = pluginManager->getPluginT<QcwViewCreator>(editorType))
    {
        QString label = creator->description();
        if (label.endsWith(QStringLiteral(" editor"), Qt::CaseInsensitive))
        {
            label.chop(QStringLiteral(" editor").size());
            label += QStringLiteral(" Editor");
        }
        else if (label.endsWith(QStringLiteral(" language support"), Qt::CaseInsensitive))
        {
            label.chop(QStringLiteral(" language support").size());
            label += QStringLiteral(" Editor");
        }
        if (!label.isEmpty())
        {
            return label;
        }
    }
    return editorType;
}

QIcon SuProjectViewPrivate::editorIcon(const QString& editorType) const
{
    if (auto* creator = pluginManager->getPluginT<QcwViewCreator>(editorType))
    {
        return creator->defaultViewIcon();
    }
    return {};
}

QStringList SuProjectViewPrivate::openWithEditorTypes(const QString& path) const
{
    auto* registry = SuFileTypeRegistry::instance();
    QStringList editors = registry->textEditorTypes();
    const QString detected = registry->editorForPath(path);
    if (!detected.isEmpty() && !editors.contains(detected))
    {
        editors.append(detected);
    }

    std::sort(editors.begin(), editors.end(), [this](const QString& left, const QString& right)
    {
        const QString leftLabel = editorLabel(left);
        const QString rightLabel = editorLabel(right);
        const int compare = leftLabel.compare(rightLabel, Qt::CaseInsensitive);
        return compare != 0 ? compare < 0 : left < right;
    });
    return editors;
}

void SuProjectViewPrivate::openWithOther(const QString& path, const QStringList& editorTypes)
{
    QDialog dialog { owner };
    dialog.setWindowTitle(SuProjectView::tr("Open With"));

    auto* layout = new QVBoxLayout { &dialog };
    auto* list = new QcwTabListWidget { true, &dialog };
    list->setObjectName(QStringLiteral("openWithEditorList"));
    const QFont font = list->font();
    for (const QString& editorType : editorTypes)
    {
        auto* item = list->addItem(editorLabel(editorType), editorIcon(editorType), font);
        item->setData(editorType, Qt::UserRole);
    }
    layout->addWidget(list);

    QString chosen;
    QObject::connect(list, &QcwTabListWidget::itemSelected, &dialog, [&dialog, &chosen](QStandardItem* item)
    {
        chosen = item->data(Qt::UserRole).toString();
        dialog.accept();
    });

    const QSize hint = list->sizeHint();
    dialog.resize(qMax(420, hint.width() + 28), qMin(520, qMax(320, hint.height() + 28)));
    if (dialog.exec() == QDialog::Accepted && !chosen.isEmpty())
    {
        emit owner->fileActivatedWith(path, chosen);
    }
}

void SuProjectViewPrivate::rebuildOpenWithMenu()
{
    if (!openWithMenu)
    {
        return;
    }

    openWithMenu->clear();
    const SuProjectItem* item = currentItem();
    if (!item || !item->isFile || item->isVirtualNode)
    {
        return;
    }

    const QString path = item->fullPath();
    if (path.isEmpty() || !QFileInfo::exists(path))
    {
        return;
    }

    auto* registry = SuFileTypeRegistry::instance();
    const QString defaultType = registry->editorForPath(path);
    const QString genericType = registry->defaultEditor();

    QStringList candidates;
    const auto addEditor = [this, &candidates, &path](const QString& editorType)
    {
        if (editorType.isEmpty() || candidates.contains(editorType))
        {
            return;
        }
        candidates.append(editorType);
        auto* action = openWithMenu->addAction(editorLabel(editorType));
        QObject::connect(action, &QAction::triggered, owner, [this, path, editorType]()
        {
            emit owner->fileActivatedWith(path, editorType);
        });
    };

    addEditor(genericType);
    addEditor(defaultType);

    if (!candidates.isEmpty())
    {
        openWithMenu->addSeparator();
    }

    auto* systemEditor = openWithMenu->addAction(SuProjectView::tr("System Editor"));
    QObject::connect(systemEditor, &QAction::triggered, owner, [this, path]()
    {
        if (!QDesktopServices::openUrl(QUrl::fromLocalFile(path)))
        {
            QMessageBox::warning(
                owner, SuProjectView::tr("Open Failed"),
                SuProjectView::tr("Could not open %1 with the system editor.").arg(QDir::toNativeSeparators(path)));
        }
    });

    const QStringList availableEditors = openWithEditorTypes(path);
    auto* other = openWithMenu->addAction(SuProjectView::tr("Other..."));
    other->setEnabled(!availableEditors.isEmpty());
    QObject::connect(other, &QAction::triggered, owner, [this, path, availableEditors]()
    {
        openWithOther(path, availableEditors);
    });
}

void SuProjectViewPrivate::renameSelection(const SuProjectItem* item)
{
    if (!item || item->isVirtualNode)
    {
        return;
    }

    if (item->isProjectNode())
    {
        renameProject(item);
    }
    else
    {
        renameEntry(item);
    }
}

void SuProjectViewPrivate::renameProject(const SuProjectItem* item)
{
    if (!item || !item->isProjectNode())
    {
        return;
    }

    bool accepted = false;
    const QString name =
        QInputDialog::getText(owner, SuProjectView::tr("Rename Project"), SuProjectView::tr("New project name:"),
                              QLineEdit::Normal, item->project, &accepted)
            .trimmed();
    if (!accepted || name.isEmpty() || name == item->project)
    {
        return;
    }

    QString error;
    if (!projectManager->rename(name, item->project, &error))
    {
        QMessageBox::warning(
            owner, SuProjectView::tr("Rename Project"),
            error.isEmpty() ? SuProjectView::tr("The project could not be renamed to '%1'.").arg(name) : error);
    }
}

void SuProjectViewPrivate::renameEntry(const SuProjectItem* item)
{
    const QString source = item ? item->fullPath() : QString {};
    if (source.isEmpty())
    {
        return;
    }

    const QFileInfo info { source };
    if (!info.exists() || !QFileInfo { info.absolutePath() }.isWritable())
    {
        QMessageBox::warning(owner, SuProjectView::tr("Rename"),
                             SuProjectView::tr("The selected item cannot be renamed."));
        return;
    }

    bool accepted = false;
    const QString name = QInputDialog::getText(owner, SuProjectView::tr("Rename"), SuProjectView::tr("New name:"),
                                               QLineEdit::Normal, info.fileName(), &accepted)
                             .trimmed();
    if (!accepted || name.isEmpty() || name == info.fileName())
    {
        return;
    }

    QString error;
    if (!operations->rename(source, name, &error))
    {
        QMessageBox::warning(owner, SuProjectView::tr("Rename"),
                             error.isEmpty() ? SuProjectView::tr("The item could not be renamed.") : error);
        return;
    }

    refreshPath(info.absolutePath());
}

void SuProjectViewPrivate::removeProject(const SuProjectItem* item)
{
    if (!item || !item->isProjectNode())
    {
        return;
    }

    QDialog dialog { owner };
    dialog.setWindowTitle(SuProjectView::tr("Remove Project"));

    auto* layout = new QVBoxLayout { &dialog };
    auto* message = new QLabel { SuProjectView::tr("Remove '%1' from the workspace?").arg(item->project), &dialog };
    message->setWordWrap(true);
    layout->addWidget(message);

    auto* deleteDirectory = new QCheckBox { SuProjectView::tr("Also delete the project directory from disk"), &dialog };
    deleteDirectory->setToolTip(
        SuProjectView::tr("The project directory and its .gusu settings will be deleted permanently."));
    layout->addWidget(deleteDirectory);

    auto* buttons = new QDialogButtonBox { QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog };
    buttons->button(QDialogButtonBox::Ok)->setText(SuProjectView::tr("Remove"));
    layout->addWidget(buttons);

    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);

    if (dialog.exec() != QDialog::Accepted)
    {
        return;
    }

    const QString name = item->project;
    const bool deleteFiles = deleteDirectory->isChecked();
    const SuProject* project = projectManager->getByName(name);
    const QString location = project ? project->location() : QString {};

    // Deleting the directory takes the open files under it with it, so the editors are asked
    // before the manager removes anything.
    if (!deleteFiles || !sink || location.isEmpty())
    {
        finishRemoveProject(name, deleteFiles, location);
        return;
    }

    const QPointer<SuProjectView> view { owner };
    sink->prepareRemoval({ location }, [view, name, location](bool allowed)
    {
        if (!allowed || !view)
        {
            return;
        }

        view->impl->finishRemoveProject(name, true, location);
    });
}

void SuProjectViewPrivate::finishRemoveProject(const QString& name, bool deleteDirectory, const QString& location)
{
    QString error;
    if (!projectManager->remove(name, deleteDirectory, &error))
    {
        if (!error.isEmpty())
        {
            QMessageBox::warning(owner, SuProjectView::tr("Remove Project"), error);
        }
        return;
    }

    if (deleteDirectory && sink && !location.isEmpty())
    {
        sink->pathsRemoved({ location });
    }
}

void SuProjectViewPrivate::showProperties(const SuProjectItem* item)
{
    SuProject* project = projectForItem(item);
    if (!project)
    {
        return;
    }

    QDialog dialog { owner };
    dialog.setWindowTitle(SuProjectView::tr("Project Info"));
    auto* layout = new QFormLayout { &dialog };
    layout->addRow(SuProjectView::tr("Name:"), new QLabel { project->name(), &dialog });
    layout->addRow(SuProjectView::tr("Type:"), new QLabel { project->type(), &dialog });
    layout->addRow(SuProjectView::tr("Location:"), new QLabel { project->location(), &dialog });
    layout->addRow(SuProjectView::tr("Settings file:"), new QLabel { project->settingsFilePath(), &dialog });
    layout->addRow(
        SuProjectView::tr("Status:"),
        new QLabel { project->isOpened() ? SuProjectView::tr("Open") : SuProjectView::tr("Closed"), &dialog });

    auto* buttons = new QDialogButtonBox { QDialogButtonBox::Close, &dialog };
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    layout->addRow(buttons);
    dialog.exec();
}

void SuProjectViewPrivate::showProjectPreferences(const SuProjectItem* item)
{
    SuProject* project = projectForItem(item);
    if (!project)
    {
        return;
    }

    SuProjectPreferences::showFor(project, owner);
}

void SuProjectViewPrivate::activate(const QModelIndex& proxyIndex)
{
    SuProjectItem* item = itemForProxyIndex(proxyIndex);
    if (!item)
    {
        return;
    }

    if (!proxyIndex.data(SuProjectItemRoles::NodeTypeRole).toBool())
    {
        if (item->isProjectClosed)
        {
            projectManager->open(item->project);
        }

        // Let QTreeView's default double-click expand/collapse the directory. Toggling here as
        // well would cancel the default operation.
        return;
    }

    const QString path = item->fullPath();
    if (!path.isEmpty())
    {
        emit owner->fileActivated(path);
    }
}

void SuProjectViewPrivate::setClipboard(const QStringList& paths)
{
    clipboardPaths = paths;

    auto* mimeData = new QMimeData;
    QList<QUrl> urls;
    for (const QString& path : paths)
    {
        urls.append(QUrl::fromLocalFile(path));
    }
    mimeData->setUrls(urls);
    QApplication::clipboard()->setMimeData(mimeData);
    updateActionsState();
}

void SuProjectViewPrivate::copySelection()
{
    const auto indexes = owner->internalView()->selectionModel()->selectedIndexes();
    QStringList paths;
    for (const QModelIndex& index : indexes)
    {
        if (SuProjectItem* item = itemForProxyIndex(index); item && !item->isVirtualNode)
        {
            const QString path = item->fullPath();
            if (!path.isEmpty() && !paths.contains(path))
            {
                paths.append(path);
            }
        }
    }

    if (!paths.isEmpty())
    {
        clipboardIsCut = false;
        setClipboard(paths);
    }
}

void SuProjectViewPrivate::cutSelection()
{
    copySelection();
    if (!clipboardPaths.isEmpty())
    {
        clipboardIsCut = true;
    }
}

void SuProjectViewPrivate::paste()
{
    SuProjectItem* item = currentItem();
    const QString destination = targetDirectory(item);
    if (destination.isEmpty() || !checkWritable(item))
    {
        return;
    }

    const QMimeData* mimeData = QApplication::clipboard()->mimeData();
    QStringList sources;
    if (mimeData && mimeData->hasUrls())
    {
        for (const QUrl& url : mimeData->urls())
        {
            if (url.isLocalFile())
            {
                sources.append(url.toLocalFile());
            }
        }
    }

    if (sources.isEmpty())
    {
        return;
    }

    const bool move = clipboardIsCut;
    if (performPaste(destination, sources, move) && move)
    {
        clipboardPaths.clear();
        clipboardIsCut = false;
        QApplication::clipboard()->clear();
    }
}

void SuProjectViewPrivate::createEntry(bool directory)
{
    SuProjectItem* item = currentItem();
    const QString destination = targetDirectory(item);
    if (destination.isEmpty() || !checkWritable(item))
    {
        return;
    }

    bool accepted = false;
    const QString name =
        QInputDialog::getText(owner, directory ? SuProjectView::tr("New Folder") : SuProjectView::tr("New File"),
                              SuProjectView::tr("Name:"), QLineEdit::Normal, QString(), &accepted)
            .trimmed();
    if (!accepted || name.isEmpty())
    {
        return;
    }

    QString error;
    const bool created = directory ? operations->createDirectory(destination, name, &error) :
                                     operations->createFile(destination, name, &error);
    if (!created)
    {
        QMessageBox::warning(owner, directory ? SuProjectView::tr("New Folder") : SuProjectView::tr("New File"),
                             error.isEmpty() ? SuProjectView::tr("The item could not be created.") : error);
        return;
    }

    refreshPath(destination);
    if (!directory)
    {
        // A new file is what the user is about to work on; open it like a double-click would.
        emit owner->fileActivated(QDir { destination }.filePath(name));
    }
}

bool SuProjectViewPrivate::performPaste(const QString& destination, const QStringList& sources, bool move)
{
    const QDir destinationDir { destination };
    if (!destinationDir.exists())
    {
        return false;
    }

    bool success = true;
    QStringList errors;
    QStringList sourceParents;
    for (const QString& source : sources)
    {
        const QFileInfo sourceInfo { source };
        if (!sourceInfo.exists())
        {
            continue;
        }

        if (sourceInfo.absolutePath() == destination ||
            (sourceInfo.isDir() && (destination == source || destination.startsWith(source + QLatin1Char('/')))))
        {
            continue;
        }

        const QString target = destinationDir.filePath(sourceInfo.fileName());
        QString error;
        const bool ok = move ? operations->move(source, target, &error) : operations->copy(source, target, &error);
        if (!ok)
        {
            errors.append(error.isEmpty() ? SuProjectView::tr("'%1' could not be written.").arg(target) : error);
            success = false;
        }
        else if (move)
        {
            sourceParents.append(sourceInfo.absolutePath());
        }
    }

    if (!errors.isEmpty())
    {
        QMessageBox::warning(owner, SuProjectView::tr(move ? "Move" : "Paste"), errors.join(QLatin1Char { '\n' }));
    }

    for (const QString& sourceParent : sourceParents)
    {
        refreshPath(sourceParent);
    }
    refreshPath(destination);
    return success;
}

void SuProjectViewPrivate::deleteSelection()
{
    QList<SuProjectItem*> items;
    QSet<QString> seenPaths;
    const auto indexes = owner->internalView()->selectionModel()->selectedIndexes();
    for (const QModelIndex& index : indexes)
    {
        SuProjectItem* item = itemForProxyIndex(index);
        if (!item || item->isVirtualNode)
        {
            continue;
        }

        const QString path = item->fullPath();
        const QString key = path.isEmpty() ? item->project : path;
        if (seenPaths.contains(key))
        {
            continue;
        }
        seenPaths.insert(key);
        items.append(item);
    }

    if (items.isEmpty())
    {
        return;
    }

    QList<SuProjectItem*> projects;
    QList<SuProjectItem*> entries;
    for (SuProjectItem* item : std::as_const(items))
    {
        (item->isProjectNode() ? projects : entries).append(item);
    }

    if (!projects.isEmpty())
    {
        if (items.size() == 1)
        {
            // A project is a workspace entry plus a directory; use the same confirmation dialog
            // as Remove Project so the user chooses whether the directory goes with it.
            removeProject(projects.first());
            return;
        }

        QMessageBox::information(owner, SuProjectView::tr("Delete"),
                                 SuProjectView::tr("Remove projects one at a time."));
        return;
    }

    for (SuProjectItem* item : std::as_const(entries))
    {
        if (!checkWritable(item))
        {
            QMessageBox::warning(owner, SuProjectView::tr("Delete"), SuProjectView::tr("The project is read-only."));
            return;
        }
    }

    // A selected child of a selected directory is already covered by the parent's removal.
    std::sort(entries.begin(), entries.end(), [](const SuProjectItem* left, const SuProjectItem* right)
    {
        const QString leftPath = left->fullPath();
        const QString rightPath = right->fullPath();
        return leftPath.size() < rightPath.size();
    });

    QStringList paths;
    QSet<QString> parents;
    for (SuProjectItem* item : std::as_const(entries))
    {
        const QString path = item->fullPath();
        if (path.isEmpty())
        {
            continue;
        }

        const bool covered = std::any_of(paths.cbegin(), paths.cend(), [&path](const QString& parent)
        {
            return path.startsWith(parent + QLatin1Char { '/' });
        });
        if (covered)
        {
            continue;
        }

        paths.append(path);
        parents.insert(QFileInfo { path }.absolutePath());
    }

    if (paths.isEmpty())
    {
        return;
    }

    const auto answer =
        paths.size() == 1 ?
            QMessageBox::question(
                owner, SuProjectView::tr("Delete"),
                SuProjectView::tr("Are you sure you want to delete '%1'?").arg(QFileInfo { paths.first() }.fileName()),
                QMessageBox::Yes | QMessageBox::No) :
            QMessageBox::question(
                owner, SuProjectView::tr("Delete"),
                SuProjectView::tr("Are you sure you want to delete these %1 items?").arg(paths.size()),
                QMessageBox::Yes | QMessageBox::No);
    if (answer != QMessageBox::Yes)
    {
        return;
    }

    // The sink asks the editors before the filesystem changes, then the operation deletes and
    // closes what is left; the tree only refreshes at the end.
    const QPointer<SuProjectView> view { owner };
    const QStringList parentPaths = parents.values();
    operations->remove(paths, [view, parentPaths](bool removed)
    {
        if (!view)
        {
            return;
        }

        if (!removed)
        {
            QMessageBox::warning(view, SuProjectView::tr("Delete"),
                                 SuProjectView::tr("The items could not be deleted."));
            return;
        }

        for (const QString& parentPath : parentPaths)
        {
            view->impl->refreshPath(parentPath);
        }
    });
}

void SuProjectViewPrivate::refreshPath(const QString& path)
{
    if (model)
    {
        model->refreshPath(path);
    }
}

void SuProjectViewPrivate::setDropTarget(const QModelIndex& proxyIndex)
{
    if (auto* delegate = qobject_cast<SuProjectItemDelegate*>(owner->internalView()->itemDelegate()))
    {
        delegate->setDropTargetIndex(proxyIndex);
        owner->internalView()->viewport()->update();
    }
}

bool SuProjectViewPrivate::eventFilter(QObject* watched, QEvent* event)
{
    QTreeView* treeView = owner->internalView();
    const bool onViewport = watched == treeView->viewport();
    if (watched != treeView && !onViewport)
    {
        return false;
    }

    if (event->type() == QEvent::KeyPress)
    {
        auto* keyEvent = static_cast<QKeyEvent*>(event);
        if ((keyEvent->key() == Qt::Key_Return || keyEvent->key() == Qt::Key_Enter) &&
            keyEvent->modifiers() == Qt::NoModifier)
        {
            const QStringList files = selectedFilePaths();
            if (!files.isEmpty())
            {
                for (const QString& file : files)
                {
                    emit owner->fileActivated(file);
                }
                return true;
            }
        }
        return false;
    }

    if (event->type() == QEvent::DragEnter || event->type() == QEvent::DragMove)
    {
        if (!onViewport)
        {
            return false;
        }
        auto* dragEvent = static_cast<QDragMoveEvent*>(event);
        if (!dragEvent->mimeData()->hasUrls())
        {
            return false;
        }

        const QModelIndex hoverIndex = treeView->indexAt(dragEvent->position().toPoint());
        SuProjectItem* item = itemForProxyIndex(hoverIndex);
        const bool canDrop = item && !item->isFile && !item->isVirtualNode && !item->isProjectClosed &&
                             QFileInfo { targetDirectory(item) }.isWritable();
        setDropTarget(canDrop ? hoverIndex : QModelIndex());
        dragEvent->acceptProposedAction();
        return true;
    }
    else if (event->type() == QEvent::DragLeave)
    {
        if (!onViewport)
        {
            return false;
        }
        setDropTarget(QModelIndex());
        return true;
    }
    else if (event->type() == QEvent::Drop)
    {
        if (!onViewport)
        {
            return false;
        }
        setDropTarget(QModelIndex());
        auto* dropEvent = static_cast<QDropEvent*>(event);
        const QModelIndex dropIndex = treeView->indexAt(dropEvent->position().toPoint());
        SuProjectItem* item = itemForProxyIndex(dropIndex);
        const QString destination = targetDirectory(item);
        if (destination.isEmpty() || !checkWritable(item))
        {
            return true;
        }

        QStringList sources;
        for (const QUrl& url : dropEvent->mimeData()->urls())
        {
            if (url.isLocalFile())
            {
                sources.append(url.toLocalFile());
            }
        }

        const bool move = dropEvent->source() == treeView || dropEvent->source() == treeView->viewport();
        performPaste(destination, sources, move);
        dropEvent->acceptProposedAction();
        return true;
    }

    return false;
}

QStringList SuProjectViewPrivate::selectedFilePaths() const
{
    QStringList files;
    for (const QString& path : owner->selectedPaths())
    {
        if (QFileInfo { path }.isFile())
        {
            files.append(path);
        }
    }

    // Keep the current row first so Enter has the same primary target as a double click even
    // when several files were selected.
    const QString current = currentPath();
    if (QFileInfo { current }.isFile())
    {
        files.removeAll(current);
        files.prepend(current);
    }
    return files;
}

QT_END_NAMESPACE
