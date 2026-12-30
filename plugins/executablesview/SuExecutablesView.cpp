// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuExecutablesView.h"

#include "SuBuildGate.h"
#include "SuBuildService.h"
#include "SuDebugLaunchDialog.h"
#include "SuLaunchConfiguration.h"
#include "SuDebugService.h"
#include "SuExecutablesModel.h"
#include "SuExecutablesProxyModel.h"
#include "SuProject.h"
#include "SuProjectCreator.h"
#include "SuProjectManager.h"
#include "SuRunActionIds.h"
#include "SuRunConfigurationDialog.h"
#include "SuRunService.h"
#include "SuIconNames.h"
#include "SuIcons.h"
#include "SuIcons.h"
#include "SuToolBar.h"
#include "SuRunTypes.h"
#include "SuServices.h"

#include <QcwLambdaCommandHandler.h>
#include <QcwPluginManager.h>
#include <QcwSettings.h>
#include <QcwWindow.h>
#include <QcwFixedRowHeightItemDelegate.h>

#include <QAbstractItemModel>
#include <QAction>
#include <QApplication>
#include <QClipboard>
#include <QDialog>
#include <QDesktopServices>
#include <QFileInfo>
#include <QIcon>
#include <QInputDialog>
#include <QMenu>
#include <QSettings>
#include <QStatusBar>
#include <QToolBar>
#include <QTreeView>
#include <QUrl>

QT_BEGIN_NAMESPACE

namespace
{
constexpr char ShowTestsKey[] = "gusu/run/executables/showTests";

} // namespace

SuExecutablesView::SuExecutablesView(QWidget* parent) :
    SuTreeView { parent }
{
    setWindowTitle(tr("Executables"));
    setAccessibleName(tr("Executables"));
    setAccessibleDescription(tr("Executables produced by the open projects, grouped by build configuration. "
                                "Double-click one to run it."));

    mToolBar = new SuToolBar { this };
    mToolBar->setObjectName(QStringLiteral("executablesToolBar"));
    mToolBar->setToolButtonStyle(Qt::ToolButtonIconOnly);
    mToolBar->setMovable(false);
    mToolBar->setFloatable(false);
    mToolBar->setAccessibleName(tr("Executables toolbar"));

    mRunHandler = new QcwLambdaCommandHandler { this };
    mRunHandler->onEnabled([this]()
    {
        return canRun();
    });
    mRunHandler->onExecute([this](const QVariantMap&)
    {
        runSelected();
    });
}

QToolBar* SuExecutablesView::topRightToolBar() const
{
    return mToolBar;
}

QHash<QString, QcwCommandHandler*> SuExecutablesView::commandHandlers() const
{
    return { { QString { SuRunActionIds::Run }, mRunHandler } };
}

bool SuExecutablesView::showTests() const
{
    return mShowTestsAction ? mShowTestsAction->isChecked() : false;
}

void SuExecutablesView::setShowTests(bool show)
{
    if (mShowTestsAction && mShowTestsAction->isChecked() == show)
    {
        return;
    }

    if (mShowTestsAction)
    {
        mShowTestsAction->setChecked(show);
    }
    if (auto* proxy = qobject_cast<SuExecutablesProxyModel*>(proxyModel()))
    {
        proxy->setShowTests(show);
    }
}

bool SuExecutablesView::postSetupUi()
{
    auto* view = internalView();
    if (!view)
    {
        return false;
    }

    view->setHeaderHidden(true);
    view->setUniformRowHeights(true);
    view->setRootIsDecorated(true);
    view->setFrameShape(QFrame::NoFrame);
    view->setEditTriggers(QAbstractItemView::NoEditTriggers);
    view->setExpandsOnDoubleClick(true);
    view->setItemDelegate(new QcwFixedRowHeightItemDelegate { view });

    auto* proxy = qobject_cast<SuExecutablesProxyModel*>(proxyModel());
    if (proxy)
    {
        proxy->setShowTests(QcwSettings::get().value(QLatin1String { ShowTestsKey }, false).toBool());
        proxy->setDynamicSortFilter(true);
    }

    connect(view, &QTreeView::activated, this, [this](const QModelIndex& proxyIndex)
    {
        SuBuildArtifact artifact;
        if (artifactAt(proxyIndex, &artifact))
        {
            runSelected();
        }
    });

    if (auto* source = sourceModel())
    {
        connect(source, &QAbstractItemModel::rowsInserted, this, [this](const QModelIndex& parent, int first, int last)
        {
            auto* tree = internalView();
            auto* proxy = proxyModel();
            if (!tree || !proxy || !sourceModel())
            {
                return;
            }

            // Only a newly inserted project expands its new configuration children. A
            // configuration whose executable children are rebuilt on every refresh must keep
            // the user's collapsed state.
            if (parent.isValid() && !parent.parent().isValid() &&
                !parent.data(SuExecutablesModel::IsTestsGroupRole).toBool())
            {
                const QModelIndex proxyParent = proxy->mapFromSource(parent);
                if (proxyParent.isValid())
                {
                    tree->expand(proxyParent);
                }
            }

            for (int row = first; row <= last; ++row)
            {
                const QModelIndex sourceIndex = sourceModel()->index(row, 0, parent);
                if (sourceIndex.data(SuExecutablesModel::IsTestsGroupRole).toBool())
                {
                    continue;
                }
                const QModelIndex proxyIndex = proxy->mapFromSource(sourceIndex);
                if (proxyIndex.isValid())
                {
                    tree->expand(proxyIndex);
                }
            }
        });
    }

    expandInitialRows();
    return true;
}

void SuExecutablesView::expandInitialRows()
{
    auto* tree = internalView();
    auto* proxy = proxyModel();
    auto* source = sourceModel();
    if (!tree || !proxy || !source)
    {
        return;
    }

    const int projects = source->rowCount(QModelIndex());
    for (int projectRow = 0; projectRow < projects; ++projectRow)
    {
        const QModelIndex project = source->index(projectRow, 0);
        const QModelIndex projectProxy = proxy->mapFromSource(project);
        if (projectProxy.isValid())
        {
            tree->expand(projectProxy);
        }

        const int configurations = source->rowCount(project);
        for (int configurationRow = 0; configurationRow < configurations; ++configurationRow)
        {
            const QModelIndex configuration = source->index(configurationRow, 0, project);
            const QModelIndex configurationProxy = proxy->mapFromSource(configuration);
            if (configurationProxy.isValid())
            {
                tree->expand(configurationProxy);
            }
        }
    }
}

void SuExecutablesView::prepareExtraActions()
{
    mRunAction = new QAction { tr("Run"), this };
    mRunAction->setObjectName(QStringLiteral("executablesRun"));
    mRunAction->setIcon(SuIcons::icon(SuIconNames::Play));
    mRunAction->setStatusTip(tr("Run the selected executable"));
    connect(mRunAction, &QAction::triggered, this, &SuExecutablesView::runSelected);
    namedActions().insert(SuRunActionIds::Run, mRunAction);

    mDebugAction = new QAction { tr("Debug"), this };
    mDebugAction->setObjectName(QStringLiteral("executablesDebug"));
    mDebugAction->setIcon(SuIcons::icon(SuIconNames::Debug));
    mDebugAction->setStatusTip(tr("Debug the selected executable with the last configuration"));
    connect(mDebugAction, &QAction::triggered, this, &SuExecutablesView::debugSelected);

    mRunConfigAction = new QAction { tr("Run Configuration..."), this };
    mRunConfigAction->setObjectName(QStringLiteral("executablesRunConfiguration"));
    mRunConfigAction->setIcon(SuIcons::icon(SuIconNames::Gear));
    mRunConfigAction->setStatusTip(tr("Edit the arguments, working directory and environment Run and Debug share"));
    connect(mRunConfigAction, &QAction::triggered, this, &SuExecutablesView::configureRun);

    mDebugConfigAction = new QAction { tr("Debug Configuration..."), this };
    mDebugConfigAction->setObjectName(QStringLiteral("executablesDebugConfiguration"));
    mDebugConfigAction->setIcon(SuIcons::icon(SuIconNames::Gear));
    mDebugConfigAction->setStatusTip(tr("Edit the launch configuration and start debugging"));
    connect(mDebugConfigAction, &QAction::triggered, this, &SuExecutablesView::configureDebug);

    mAttachAction = new QAction { tr("Attach to Process..."), this };
    mAttachAction->setObjectName(QStringLiteral("executablesDebugAttach"));
    mAttachAction->setIcon(SuIcons::icon(SuIconNames::Debug));
    mAttachAction->setStatusTip(tr("Attach the debugger to a running process"));
    connect(mAttachAction, &QAction::triggered, this, &SuExecutablesView::attachToProcess);

    mOpenFolderAction = new QAction { tr("Open Containing Folder"), this };
    mOpenFolderAction->setObjectName(QStringLiteral("executablesOpenFolder"));
    mOpenFolderAction->setStatusTip(tr("Open the directory containing the selected executable"));
    connect(mOpenFolderAction, &QAction::triggered, this, &SuExecutablesView::openContainingFolder);
    namedActions().insert(SuRunActionIds::OpenContainingFolder, mOpenFolderAction);

    mCopyPathAction = new QAction { tr("Copy Path"), this };
    mCopyPathAction->setObjectName(QStringLiteral("executablesCopyPath"));
    mCopyPathAction->setStatusTip(tr("Copy the selected executable's path to the clipboard"));
    connect(mCopyPathAction, &QAction::triggered, this, &SuExecutablesView::copyPath);
    namedActions().insert(SuRunActionIds::CopyPath, mCopyPathAction);

    mRefreshAction = new QAction { tr("Refresh"), this };
    mRefreshAction->setObjectName(QStringLiteral("executablesRefresh"));
    mRefreshAction->setIcon(SuIcons::icon(SuIconNames::Refresh));
    mRefreshAction->setStatusTip(tr("Rescan the open projects' build directories"));
    connect(mRefreshAction, &QAction::triggered, this, &SuExecutablesView::refreshArtifacts);
    namedActions().insert(SuRunActionIds::RefreshExecutables, mRefreshAction);

    mShowTestsAction = new QAction { tr("Show Tests"), this };
    mShowTestsAction->setObjectName(QStringLiteral("executablesShowTests"));
    mShowTestsAction->setIcon(SuIcons::icon(SuIconNames::Beaker));
    mShowTestsAction->setCheckable(true);
    mShowTestsAction->setStatusTip(tr("Show CTest executables under a Tests group"));
    connect(mShowTestsAction, &QAction::toggled, this, [this](bool checked)
    {
        if (auto* proxy = qobject_cast<SuExecutablesProxyModel*>(proxyModel()))
        {
            proxy->setShowTests(checked);
        }
        QSettings settings = QcwSettings::get();
        settings.setValue(QLatin1String { ShowTestsKey }, checked);
        settings.sync();
    });
    namedActions().insert(SuRunActionIds::ShowTests, mShowTestsAction);

    if (auto* proxy = qobject_cast<SuExecutablesProxyModel*>(proxyModel()))
    {
        mShowTestsAction->setChecked(proxy->showTests());
    }

    contextMenu()->addAction(mRunAction);
    contextMenu()->addAction(mRunConfigAction);
    contextMenu()->addAction(mDebugAction);
    contextMenu()->addAction(mDebugConfigAction);
    contextMenu()->addAction(mAttachAction);
    contextMenu()->addSeparator();
    contextMenu()->addAction(mOpenFolderAction);
    contextMenu()->addAction(mCopyPathAction);
    contextMenu()->addAction(mRefreshAction);
    contextMenu()->addAction(mShowTestsAction);
    contextMenu()->addSeparator();

    updateActionsState();
}

void SuExecutablesView::retranslateUi()
{
    SuTreeView::retranslateUi();

    if (mRunAction)
    {
        mRunAction->setText(tr("Run"));
        mRunAction->setToolTip(tr("Run"));
        mRunAction->setStatusTip(tr("Run the selected executable"));
    }
    if (mDebugAction)
    {
        mDebugAction->setText(tr("Debug"));
        mDebugAction->setToolTip(tr("Debug"));
        mDebugAction->setStatusTip(tr("Debug the selected executable with the last configuration"));
    }
    if (mRunConfigAction)
    {
        mRunConfigAction->setText(tr("Run Configuration..."));
        mRunConfigAction->setToolTip(tr("Run Configuration..."));
        mRunConfigAction->setStatusTip(tr("Edit the arguments, working directory and environment Run and Debug share"));
    }
    if (mDebugConfigAction)
    {
        mDebugConfigAction->setText(tr("Debug Configuration..."));
        mDebugConfigAction->setToolTip(tr("Debug Configuration..."));
        mDebugConfigAction->setStatusTip(tr("Edit the launch configuration and start debugging"));
    }
    if (mAttachAction)
    {
        mAttachAction->setText(tr("Attach to Process..."));
        mAttachAction->setToolTip(tr("Attach to Process..."));
        mAttachAction->setStatusTip(tr("Attach the debugger to a running process"));
    }
    if (mOpenFolderAction)
    {
        mOpenFolderAction->setText(tr("Open Containing Folder"));
        mOpenFolderAction->setToolTip(tr("Open Containing Folder"));
        mOpenFolderAction->setStatusTip(tr("Open the directory containing the selected executable"));
    }
    if (mCopyPathAction)
    {
        mCopyPathAction->setText(tr("Copy Path"));
        mCopyPathAction->setToolTip(tr("Copy Path"));
        mCopyPathAction->setStatusTip(tr("Copy the selected executable's path to the clipboard"));
    }
    if (mRefreshAction)
    {
        mRefreshAction->setText(tr("Refresh"));
        mRefreshAction->setToolTip(tr("Refresh"));
        mRefreshAction->setStatusTip(tr("Rescan the open projects' build directories"));
    }
    if (mShowTestsAction)
    {
        mShowTestsAction->setText(tr("Show Tests"));
        mShowTestsAction->setToolTip(tr("Show Tests"));
        mShowTestsAction->setStatusTip(tr("Show CTest executables under a Tests group"));
    }
    if (mToolBar)
    {
        mToolBar->setAccessibleName(tr("Executables toolbar"));
    }

    populateToolBar();
}

void SuExecutablesView::populateToolBar()
{
    if (!mToolBar)
    {
        return;
    }

    mToolBar->clear();
    // Run first, then its configuration, then Debug with its configuration: the pair of
    // actions that start something sits next to the action that edits its settings.
    if (mRunAction)
    {
        mToolBar->addAction(mRunAction);
    }
    if (mRunConfigAction)
    {
        mToolBar->addAction(mRunConfigAction);
    }
    if (mDebugAction)
    {
        mToolBar->addAction(mDebugAction);
    }
    if (mDebugConfigAction)
    {
        mToolBar->addAction(mDebugConfigAction);
    }
    if (mRefreshAction)
    {
        mToolBar->addAction(mRefreshAction);
    }
    mToolBar->addSeparator();
    if (mShowTestsAction)
    {
        mToolBar->addAction(mShowTestsAction);
    }
    mToolBar->addSeparator();

    const QLatin1String standard[] { SuTreeView::ExpandAll, SuTreeView::CollapseAll };
    for (const QLatin1String& key : standard)
    {
        if (QAction* action = namedActions().value(key))
        {
            mToolBar->addAction(action);
        }
    }
}

void SuExecutablesView::updateActionsState()
{
    SuTreeView::updateActionsState();
    if (mRunAction)
    {
        mRunAction->setEnabled(canRun());
    }
    if (mDebugAction)
    {
        mDebugAction->setEnabled(canDebug());
    }
    if (mRunConfigAction)
    {
        mRunConfigAction->setEnabled(hasSelectedArtifact());
    }
    if (mDebugConfigAction)
    {
        mDebugConfigAction->setEnabled(canDebug());
    }
    if (mAttachAction)
    {
        mAttachAction->setEnabled(SuServices::get<SuDebugService>() != nullptr);
    }
    if (mOpenFolderAction)
    {
        mOpenFolderAction->setEnabled(hasSelectedArtifact());
    }
    if (mCopyPathAction)
    {
        mCopyPathAction->setEnabled(hasSelectedArtifact());
    }
    if (mRefreshAction)
    {
        mRefreshAction->setEnabled(SuServices::get<SuBuildService>() != nullptr);
    }
    if (mRunHandler)
    {
        mRunHandler->notifyStateChanged();
    }
}

bool SuExecutablesView::canRun() const
{
    return SuServices::get<SuRunService>() && hasSelectedArtifact();
}

bool SuExecutablesView::canDebug() const
{
    return SuServices::get<SuDebugService>() && hasSelectedArtifact();
}

bool SuExecutablesView::hasSelectedArtifact() const
{
    SuBuildArtifact artifact;
    return artifactAt(internalView() ? internalView()->currentIndex() : QModelIndex(), &artifact);
}

bool SuExecutablesView::artifactAt(const QModelIndex& proxyIndex, SuBuildArtifact* artifact) const
{
    if (!artifact || !proxyIndex.isValid() || !proxyModel())
    {
        return false;
    }

    const QModelIndex sourceIndex = proxyModel()->mapToSource(proxyIndex);
    const QVariant value = sourceIndex.data(SuExecutablesModel::ArtifactRole);
    if (!value.isValid())
    {
        return false;
    }

    *artifact = value.value<SuBuildArtifact>();
    return artifact->kind == SuBuildArtifactKind::Executable ||
           artifact->kind == SuBuildArtifactKind::Script;
}

void SuExecutablesView::openContainingFolder()
{
    SuBuildArtifact artifact;
    if (!artifactAt(internalView() ? internalView()->currentIndex() : QModelIndex(), &artifact))
    {
        return;
    }
    QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo { artifact.path }.absolutePath()));
}

void SuExecutablesView::copyPath()
{
    SuBuildArtifact artifact;
    if (!artifactAt(internalView() ? internalView()->currentIndex() : QModelIndex(), &artifact))
    {
        return;
    }
    QApplication::clipboard()->setText(artifact.path);
}

void SuExecutablesView::refreshArtifacts()
{
    if (auto* service = SuServices::get<SuBuildService>())
    {
        service->refreshArtifacts();
        showStatus(tr("Refreshing executable list..."));
    }
}

void SuExecutablesView::runSelected()
{
    SuBuildArtifact artifact;
    if (!artifactAt(internalView() ? internalView()->currentIndex() : QModelIndex(), &artifact))
    {
        showStatus(tr("Select an executable first."));
        return;
    }
    if (!SuServices::get<SuRunService>())
    {
        showStatus(tr("The run service is not available."));
        return;
    }

    runWhenBuilt(artifact);
}

void SuExecutablesView::runWhenBuilt(const SuBuildArtifact& artifact)
{
    auto* build = SuServices::get<SuBuildService>();
    if (!build)
    {
        showStatus(tr("The build service is not available."));
        return;
    }

    showStatus(tr("Building %1 before running %2...").arg(artifact.projectName, artifact.targetName));
    launchGate()->buildBeforeLaunch(artifact.projectName, artifact.configurationId,
                                    [this, artifact](bool success, const QString& message)
    {
        if (!success)
        {
            showStatus(message);
            return;
        }
        startRun(artifact);
    });
}

void SuExecutablesView::startRun(const SuBuildArtifact& artifact)
{
    const bool interpreted = artifact.kind == SuBuildArtifactKind::Script && !artifact.runnerProgram.isEmpty();
    const QFileInfo artifactFile { artifact.path };
    const QFileInfo runnerFile { artifact.runnerProgram };
    if (!artifactFile.isFile() ||
        (interpreted ? (!runnerFile.isFile() || !runnerFile.isExecutable()) : !artifactFile.isExecutable()))
    {
        showStatus(tr("The executable no longer exists: %1").arg(artifact.path));
        if (auto* build = SuServices::get<SuBuildService>())
        {
            build->refreshArtifacts(artifact.projectName);
        }
        return;
    }

    auto* service = SuServices::get<SuRunService>();
    if (!service)
    {
        showStatus(tr("The run service is not available."));
        return;
    }

    const QString projectDirectory = artifactProjectDirectory(artifact);
    // The target's launch configuration is shared with Debug: one place to set arguments, the
    // working directory and the environment for both actions.
    const SuLaunchConfiguration configuration =
        SuLaunchConfiguration::load(projectManager->getByName(artifact.projectName), artifact.targetName);

    SuRunRequest request;
    request.projectName = artifact.projectName;
    request.projectDirectory = projectDirectory;
    request.targetName = artifact.targetName;
    request.executablePath = interpreted ? artifact.runnerProgram : artifact.path;
    request.configurationId = artifact.configurationId;
    request.configurationLabel = artifact.configurationLabel;
    request.buildDirectory = artifact.buildDirectory;
    request.arguments = configuration.arguments;
    if (interpreted)
    {
        request.arguments = artifact.runnerArguments + QStringList { artifact.path } + request.arguments;
    }
    request.environment = configuration.environment;
    request.workingDirectory =
        configuration.workingDirectory.isEmpty() ? projectDirectory : configuration.workingDirectory;

    QString error;
    const QString runId = service->start(request, this, &error);
    if (runId.isEmpty())
    {
        showStatus(error.isEmpty() ? tr("The executable could not be started.") : error);
    }
}

void SuExecutablesView::debugSelected()
{
    SuBuildArtifact artifact;
    if (!artifactAt(internalView() ? internalView()->currentIndex() : QModelIndex(), &artifact))
    {
        showStatus(tr("Select an executable first."));
        return;
    }
    if (!SuServices::get<SuDebugService>())
    {
        showStatus(tr("The debug service is not available."));
        return;
    }

    debugWhenBuilt(artifact);
}

void SuExecutablesView::debugWhenBuilt(const SuBuildArtifact& artifact)
{
    auto* build = SuServices::get<SuBuildService>();
    if (!build)
    {
        showStatus(tr("The build service is not available."));
        return;
    }

    // The Executables view is the regular debug entry: the launch configuration of the target
    // supplies arguments, environment and working directory, the program always follows the
    // artifact, and the debug dialog's own settings only add the debugger switches.
    SuDebugLaunchRequest request = SuDebugLaunchDialog::lastRequest();
    request.mode = SuDebugLaunchRequest::Mode::Launch;
    request.program = artifact.path;
    if (artifact.kind == SuBuildArtifactKind::Script)
    {
        request.stopAtMain = false;
        request.interpreter = artifact.runnerProgram;
        request.adapterProgram = artifact.debugAdapterProgram;
        request.adapterArguments = artifact.debugAdapterArguments;
    }
    const QString projectDirectory = artifactProjectDirectory(artifact);
    const SuLaunchConfiguration configuration =
        SuLaunchConfiguration::load(projectManager->getByName(artifact.projectName), artifact.targetName);
    request.arguments = configuration.arguments;
    request.environment = configuration.environment;
    request.workingDirectory =
        configuration.workingDirectory.isEmpty() ? projectDirectory : configuration.workingDirectory;

    showStatus(tr("Building %1 before debugging %2...").arg(artifact.projectName, artifact.targetName));
    launchGate()->buildBeforeLaunch(artifact.projectName, artifact.configurationId,
                                    [this, request](bool success, const QString& message)
    {
        if (!success)
        {
            showStatus(message);
            return;
        }
        startDebug(request);
    });
}

void SuExecutablesView::startDebug(const SuDebugLaunchRequest& request)
{
    const bool interpreted = !request.interpreter.isEmpty();
    if (!QFileInfo { request.program }.isFile() ||
        (interpreted ? (!QFileInfo { request.interpreter }.isFile() ||
                        !QFileInfo { request.interpreter }.isExecutable())
                     : !QFileInfo { request.program }.isExecutable()))
    {
        showStatus(tr("The executable no longer exists: %1").arg(request.program));
        if (auto* build = SuServices::get<SuBuildService>())
        {
            if (auto* project = projectManager->containingProject(request.program))
            {
                build->refreshArtifacts(project->name());
            }
        }
        return;
    }

    auto* service = SuServices::get<SuDebugService>();
    if (!service)
    {
        showStatus(tr("The debug service is not available."));
        return;
    }

    // The Debugger preferences page is keyed by the project type's toolchain provider; fill
    // the scope here so the service can pick the user's default debugger.
    SuDebugLaunchRequest effective = request;
    if (effective.adapterScope.isEmpty() || effective.debuggerId.isEmpty())
    {
        if (auto* project = projectManager->containingProject(effective.program))
        {
            if (effective.adapterScope.isEmpty())
            {
                if (auto* creator = pluginManager->getPluginT<SuProjectCreator>(project->type()))
                {
                    effective.adapterScope = creator->toolchainProviderId();
                }
            }
            if (effective.debuggerId.isEmpty())
            {
                effective.debuggerId = project->settingValue(QStringLiteral("debug/debugger")).toString();
            }
        }
    }

    if (!service->startSession(this, effective))
    {
        showStatus(tr("The debug session could not be started."));
    }
    else
    {
        // The adapter (especially lldb-dap) can spend seconds loading symbols before the first
        // stop; say so instead of leaving the Executables status on the previous build message.
        showStatus(tr("Starting debugger..."));
    }
}

void SuExecutablesView::configureRun()
{
    SuBuildArtifact artifact;
    if (!artifactAt(internalView() ? internalView()->currentIndex() : QModelIndex(), &artifact))
    {
        showStatus(tr("Select an executable first."));
        return;
    }
    SuProject* project = projectManager->getByName(artifact.projectName);
    if (!project)
    {
        showStatus(tr("The project of the selected executable is not open."));
        return;
    }

    SuRunConfigurationDialog dialog { project, artifact.targetName, this };
    if (dialog.exec() == QDialog::Accepted)
    {
        showStatus(tr("Run configuration saved for %1.").arg(artifact.targetName));
    }
}

void SuExecutablesView::configureDebug()
{
    auto* service = SuServices::get<SuDebugService>();
    if (!service)
    {
        showStatus(tr("The debug service is not available."));
        return;
    }

    SuDebugLaunchRequest request = SuDebugLaunchDialog::lastRequest();
    SuBuildArtifact artifact;
    const bool hasArtifact = artifactAt(internalView() ? internalView()->currentIndex() : QModelIndex(), &artifact);
    SuProject* artifactProject = hasArtifact ? projectManager->getByName(artifact.projectName) : nullptr;
    SuLaunchConfiguration launch;
    if (hasArtifact)
    {
        // The dialog edits the same per-target configuration Run uses; the debugger switches
        // keep coming from lastRequest()/saveRequest().
        launch = SuLaunchConfiguration::load(artifactProject, artifact.targetName);
        request.program = artifact.path;
        request.arguments = launch.arguments;
        request.environment = launch.environment;
        request.workingDirectory =
            launch.workingDirectory.isEmpty() ? artifactProjectDirectory(artifact) : launch.workingDirectory;
    }

    SuDebugLaunchDialog dialog { this };
    dialog.setRequest(request);
    if (dialog.exec() != QDialog::Accepted)
    {
        return;
    }

    const SuDebugLaunchRequest accepted = dialog.request();
    if (hasArtifact && artifactProject)
    {
        launch.arguments = accepted.arguments;
        launch.environment = accepted.environment;
        launch.workingDirectory =
            accepted.workingDirectory == artifactProjectDirectory(artifact) ? QString {} : accepted.workingDirectory;
        if (!launch.save(artifactProject, artifact.targetName))
        {
            showStatus(tr("The launch configuration could not be saved."));
        }
    }
    QString projectName;
    QString configurationId;
    if (hasArtifact)
    {
        projectName = artifact.projectName;
        configurationId = artifact.configurationId;
    }
    if (projectName.isEmpty() && !accepted.program.isEmpty())
    {
        if (auto* project = projectManager->containingProject(accepted.program))
        {
            projectName = project->name();
        }
    }

    // No owning project (for example a hand-entered program outside the workspace): there is
    // nothing to build, so the configured launch starts directly.
    if (projectName.isEmpty())
    {
        startDebug(accepted);
        return;
    }

    configureDebugWhenBuilt(accepted, projectName, configurationId);
}

void SuExecutablesView::configureDebugWhenBuilt(const SuDebugLaunchRequest& request,
                                                const QString& projectName,
                                                const QString& configurationId)
{
    auto* build = SuServices::get<SuBuildService>();
    if (!build)
    {
        showStatus(tr("The build service is not available."));
        return;
    }

    showStatus(tr("Building %1 before debugging...").arg(projectName));
    launchGate()->buildBeforeLaunch(projectName, configurationId, [this, request](bool success, const QString& message)
    {
        if (!success)
        {
            showStatus(message);
            return;
        }
        startDebug(request);
    });
}

void SuExecutablesView::attachToProcess()
{
    auto* service = SuServices::get<SuDebugService>();
    if (!service)
    {
        showStatus(tr("The debug service is not available."));
        return;
    }

    bool accepted = false;
    const int pid =
        QInputDialog::getInt(this, tr("Attach to Process"), tr("Process id:"), 0, 1, 2147483647, 1, &accepted);
    if (!accepted || pid <= 0)
    {
        return;
    }

    SuDebugLaunchRequest request;
    request.mode = SuDebugLaunchRequest::Mode::Attach;
    request.processId = pid;
    if (!service->startSession(this, request))
    {
        showStatus(tr("The debug session could not be attached."));
    }
}

SuBuildGate* SuExecutablesView::launchGate()
{
    if (!mLaunchGate)
    {
        mLaunchGate = new SuBuildGate { this };
    }
    mLaunchGate->setBuildService(SuServices::get<SuBuildService>());
    return mLaunchGate;
}

QString SuExecutablesView::artifactProjectDirectory(const SuBuildArtifact& artifact) const
{
    QString directory;
    if (auto* project = projectManager->getByName(artifact.projectName))
    {
        directory = project->location();
    }
    if (directory.isEmpty())
    {
        directory = QFileInfo { artifact.path }.absolutePath();
    }
    return directory;
}

void SuExecutablesView::showStatus(const QString& message)
{
    if (auto* window = owningWindow())
    {
        window->statusBar()->showMessage(message, 5000);
    }
}

QT_END_NAMESPACE
