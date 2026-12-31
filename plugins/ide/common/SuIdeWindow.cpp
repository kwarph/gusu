// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuIdeWindow.h"

#include "SuConsoleTypes.h"
#include "SuIdeWindowActionIds.h"

#include "SuBuildActionIds.h"
#include "SuBuildGate.h"
#include "SuBuildService.h"
#include "SuDebugService.h"
#include "SuEditor.h"
#include "SuTextEditor.h"
#include "SuTextViewer.h"
#include "SuEditorActionIds.h"
#include "SuEditorService.h"
#include "SuProjectBuildFileSync.h"
#include "SuIconNames.h"
#include "SuNavigateActionIds.h"
#include "SuSplitToolButton.h"
#include "SuNavigationHistory.h"
#include "SuIcons.h"
#include "SuProjectView.h"
#include "SuRunActionIds.h"
#include "SuRunService.h"
#include "SuProject.h"
#include "SuProjectManager.h"
#include "SuProjectSettingsDialog.h"
#include "SuSelectionKeys.h"
#include "SuServices.h"
#include "SuWindowActionIds.h"

#include <QcwContribution.h>
#include <QcwContributionRegistry.h>
#include <QcwCommand.h>
#include <QcwCommandRegistry.h>
#include <QcwLambdaCommandHandler.h>
#include <QcwNotification.h>
#include <QcwNotificationManager.h>
#include <QcwPerspective.h>
#include <QcwPerspectiveCreator.h>
#include <QcwPluginManager.h>
#include <QcwTabFolder.h>
#include <QcwTabFolderContainer.h>
#include <QcwTopicService.h>
#include <QcwWindowActionIds.h>

#include <QComboBox>
#include <QGuiApplication>
#include <QDir>
#include <QFileInfo>
#include <QItemSelectionModel>
#include <QKeySequence>
#include <QMenu>
#include <QMenuBar>
#include <QStatusBar>
#include <QToolBar>
#include <QToolButton>
#include <QTimer>
#include <QTreeView>

#include <utility>

QT_BEGIN_NAMESPACE

namespace
{
/// Folders the current perspective actually shows: its docked folders (excluding minimized or
/// hidden-by-maximize ones), its floating folders, and the shared folder when it is not minimized.
QList<QcwTabFolder*> visibleFoldersOf(const QcwWindow* window)
{
    QList<QcwTabFolder*> folders;
    if (!window)
    {
        return folders;
    }
    QcwPerspective* perspective = window->currentPerspective();
    if (!perspective)
    {
        return folders;
    }

    QcwTabFolderContainer* container = perspective->folderContainer();
    const auto add = [&](QcwTabFolder* folder)
    {
        if (!folder || folders.contains(folder))
        {
            return;
        }
        if (container && container->isMinimizedFolder(folder))
        {
            return;
        }
        folders.append(folder);
    };

    add(window->sharedFolder());
    if (container)
    {
        for (QcwTabFolder* folder : container->folders())
        {
            add(folder);
        }
    }
    for (QcwTabFolder* folder : perspective->floatingFolders())
    {
        add(folder);
    }
    return folders;
}
/// Command metadata is re-registered on every language change. Keep an icon that a toolbar or
/// another caller attached to the existing catalogue entry; otherwise QCW would replace the
/// action's icon with the null icon carried by the newly built metadata.
void registerCommandKeepingIcon(QcwCommandRegistry* registry, QcwCommandInfo info)
{
    if (info.icon.isNull())
    {
        const auto existing = registry->command(info.id);
        if (existing && !existing->icon.isNull())
        {
            info.icon = existing->icon;
        }
    }
    registry->registerCommand(info);
}
} // namespace

SuIdeWindow::SuIdeWindow(QWidget* parent) :
    SuIdeWindow { true, parent }
{
}

SuIdeWindow::SuIdeWindow(bool enableBuildUi, QWidget* parent) :
    SuWindow { parent }, mBuildUiEnabled { enableBuildUi }
{
    if (mBuildUiEnabled)
    {
        setupBuildMenu();
    }
    setupRunMenu();

    // QcwWorkbench calls setupUi() before trackWindow()/setWorkbench(), so the build and run
    // services are not reachable from postSetupUi() yet. Try again once the window is tracked.
    QTimer::singleShot(0, this, [this]
    {
        attachBuildService();
        attachRunService();
        attachDebugService();
        updateBuildActions();
        updateRunActions();
    });

    connect(this, &QcwWindow::currentViewChanged, this, [this](QcwView*)
    {
        if (auto* editor = qobject_cast<SuEditor*>(currentView()))
        {
            rememberActiveEditor(editor);
        }
        connectCurrentViewTitle();
        updateWindowTitle();
        updateRunActions();
    });
    connect(projectManager, &SuProjectManager::projectAdded, this, [this](const QString&)
    {
        updateWindowTitle();
    });
    connect(projectManager, &SuProjectManager::projectRemoved, this, [this](const QString&)
    {
        updateWindowTitle();
    });
    connect(projectManager, &SuProjectManager::projectOpened, this, [this](const QString&)
    {
        updateWindowTitle();
    });
    connect(projectManager, &SuProjectManager::projectClosed, this, [this](const QString&)
    {
        updateWindowTitle();
    });
    connect(projectManager, &SuProjectManager::projectRenamed, this, [this](const QString&, const QString&)
    {
        updateWindowTitle();
    });
    connect(projectManager, &SuProjectManager::projectRelocated, this, [this](const QString&, const QString&)
    {
        updateWindowTitle();
    });
    connect(this, &QcwWindow::folderAdded, this, [this](QcwTabFolder*)
    {
        connectCurrentViewTitle();
        updateWindowTitle();
    });
}

QLatin1String SuIdeWindow::debugPerspectiveType() const
{
    return {};
}

bool SuIdeWindow::buildUiEnabled() const
{
    return mBuildUiEnabled;
}

void SuIdeWindow::addProfileToolBarItems(QToolBar*)
{
}

QString SuIdeWindow::runActionLabel() const
{
    return tr("&Run");
}

bool SuIdeWindow::canRunDefault() const
{
    return !activeProjectName().isEmpty();
}

SuEditor* SuIdeWindow::activeEditor() const
{
    if (auto* editor = qobject_cast<SuEditor*>(currentView()))
    {
        return editor;
    }
    return mLastActiveEditor;
}

QString SuIdeWindow::windowTitleText() const
{
    const QString displayName = QGuiApplication::applicationDisplayName();
    return displayName.isEmpty() ? tr("Gusu IDE") : displayName;
}

void SuIdeWindow::setupMainToolBar()
{
    if (mMainToolBar)
    {
        return;
    }

    // The main tool bar is a fixed, window-level strip: a perspective switch must not change it.
    // Its entries are the window's command actions, so a menu, the tool bar and the key binding
    // all drive the same object; only the two history lists and the two menu buttons are widgets
    // of their own, because a QMenu is not something a contribution can carry.
    mMainToolBar = new QToolBar { tr("Main"), this };
    mMainToolBar->setObjectName(QStringLiteral("mainToolBar"));
    mMainToolBar->setIconSize(QSize(16, 16));
    mMainToolBar->setToolButtonStyle(Qt::ToolButtonIconOnly);
    mMainToolBar->setMovable(false);
    mMainToolBar->setFloatable(false);
    addTopToolBar(mMainToolBar);

    const auto addCommand = [this](QLatin1String commandId, QLatin1String iconName)
    {
        QAction* action = commandAction(QString(commandId));
        if (!action)
        {
            return;
        }
        if (action->icon().isNull())
        {
            action->setIcon(SuIcons::icon(iconName));
        }
        // QCW re-applies every command action's icon from the catalogue on commandsChanged, so a
        // glyph that only lives on the QAction disappears on the next registration. Publish the
        // tool bar's glyph once, and the button survives any later command update.
        if (auto info = commandRegistry->command(QString(commandId)); info && info->icon.isNull())
        {
            info->icon = action->icon();
            registerCommandKeepingIcon(commandRegistry, *info);
        }
        mMainToolBar->addAction(action);
    };

    const auto addMenuButton = [this](QMenu* menu, QLatin1String iconName, const QString& text)
    {
        auto* button = new QToolButton { mMainToolBar };
        button->setIcon(SuIcons::icon(iconName));
        button->setIconSize(QSize(16, 16));
        button->setToolTip(text);
        button->setPopupMode(QToolButton::InstantPopup);
        button->setMenu(menu);
        mMainToolBar->addWidget(button);
        return button;
    };

    const auto addActionMenuButton = [this](QAction* action, QMenu* menu)
    {
        if (!action)
        {
            return;
        }
        auto* button = new SuSplitToolButton { mMainToolBar };
        button->setAction(action, menu);
        mMainToolBar->addWidget(button);
    };

    // File
    mNewMenuButton = addMenuButton(menu(QString(SuWindowActionIds::NewMenu)), SuIconNames::NewFile, tr("New"));
    addCommand(SuWindowActionIds::OpenFileCommand, SuIconNames::GoToFile);
    mRecentMenuButton =
        addMenuButton(menu(QString(SuWindowActionIds::OpenRecentMenu)), SuIconNames::History, tr("Open Recent Files"));
    addCommand(QcwWindowActionIds::ActionSave, SuIconNames::Save);
    addCommand(QcwWindowActionIds::ActionSaveAs, SuIconNames::SaveAs);
    addCommand(QcwWindowActionIds::ActionSaveAll, SuIconNames::SaveAll);

    mMainToolBar->addSeparator();

    if (mBuildUiEnabled)
    {
        // Build: the active configuration belongs next to the Build command it drives.
        addCommand(SuBuildActionIds::Build, SuIconNames::Build);
        mBuildConfigurationCombo = new QComboBox { mMainToolBar };
        mBuildConfigurationCombo->setObjectName(QStringLiteral("mainToolBarBuildConfiguration"));
        mBuildConfigurationCombo->setSizeAdjustPolicy(QComboBox::AdjustToContents);
        mBuildConfigurationCombo->setMinimumContentsLength(6);
        mBuildConfigurationCombo->setToolTip(tr("Active build configuration"));
        mMainToolBar->addWidget(mBuildConfigurationCombo);
        QObject::connect(mBuildConfigurationCombo, &QComboBox::activated, this, [this](int index)
        {
            const QString configurationId = mBuildConfigurationCombo->itemData(index).toString();
            const QString projectName = activeProjectName();
            SuProject* project = projectManager->getByName(projectName);
            if (configurationId.isEmpty() || !project)
            {
                return;
            }
            if (!project->setSettingValue(QStringLiteral("build/activeConfiguration"), configurationId))
            {
                statusBar()->showMessage(tr("The build configuration could not be saved."), 5000);
                return;
            }
            if (mBuildService)
            {
                mBuildService->refreshArtifacts(projectName);
            }
            updateBuildActions();
            statusBar()->showMessage(tr("Build configuration: %1").arg(mBuildConfigurationCombo->itemText(index)),
                                     3000);
        });
        addCommand(SuBuildActionIds::Settings, SuIconNames::Gear);

        mMainToolBar->addSeparator();
    }

    addProfileToolBarItems(mMainToolBar);

    // Edit
    addCommand(SuEditorActionIds::FindReferences, SuIconNames::References);
    addCommand(SuWindowActionIds::FindInFiles, SuIconNames::Search);
    addCommand(SuEditorActionIds::Format, SuIconNames::Wand);
    addCommand(SuEditorActionIds::ToggleVimMode, SuIconNames::Vim);
    addCommand(SuEditorActionIds::ToggleWordWrap, SuIconNames::WordWrap);
    addCommand(SuEditorActionIds::ToggleWhitespace, SuIconNames::Whitespace);

    mMainToolBar->addSeparator();

    // Navigate: Back/Forward have the reference IDE's directional pulldowns. Previous/Next Edit
    // Location are plain buttons, like the reference IDE's GotoLast/NextEditPositionAction, which have no
    // menu; a shared "recent edits" list on both arrows would repeat the Back/Forward mistake.
    mToolBarBackMenu = new QMenu { tr("Back History"), this };
    mToolBarForwardMenu = new QMenu { tr("Forward History"), this };
    QObject::connect(mToolBarBackMenu, &QMenu::aboutToShow, this, [this]()
    {
        fillHistoryMenu(mToolBarBackMenu,
                        navigationHistory() ? navigationHistory()->backwardEntries() : QList<SuNavigationEntry> {},
                        false);
    });
    QObject::connect(mToolBarForwardMenu, &QMenu::aboutToShow, this, [this]()
    {
        fillHistoryMenu(mToolBarForwardMenu,
                        navigationHistory() ? navigationHistory()->forwardEntries() : QList<SuNavigationEntry> {},
                        true);
    });

    addActionMenuButton(commandAction(QString(SuNavigateActionIds::Back)), mToolBarBackMenu);
    addActionMenuButton(commandAction(QString(SuNavigateActionIds::Forward)), mToolBarForwardMenu);
    addCommand(SuNavigateActionIds::PreviousEdit, SuIconNames::ChevronLeft);
    addCommand(SuNavigateActionIds::NextEdit, SuIconNames::ChevronRight);
}

void SuIdeWindow::setupBuildMenu()
{
    mBuildMenu = new QMenu { tr("&Build"), this };

    QMenu* insertionPoint = navigateMenu();
    if (!insertionPoint)
    {
        insertionPoint = menu(QcwWindowActionIds::MenuWindow);
    }
    if (insertionPoint)
    {
        menuBar()->insertMenu(insertionPoint->menuAction(), mBuildMenu);
    }
    else
    {
        menuBar()->addMenu(mBuildMenu);
    }

    // The Build menu is just another contribution target. Register it before the commands and
    // contributions, so the first menu build can fill it like the standard menus.
    registeredMenus().insert(QString(SuIdeWindowActionIds::BuildMenu), mBuildMenu);
    registerBuildCommands();
    updateBuildActions();

    // The ProjectView context menu copies the window's Build actions; refreshing the labels when
    // the menu opens keeps the configuration suffix current there too.
    connect(mBuildMenu, &QMenu::aboutToShow, this, [this]()
    {
        updateBuildActions();
    });
}

void SuIdeWindow::setupRunMenu()
{
    mRunMenu = new QMenu { tr("&Run"), this };

    QMenu* insertionPoint = navigateMenu();
    if (!insertionPoint)
    {
        insertionPoint = menu(QcwWindowActionIds::MenuWindow);
    }
    if (insertionPoint)
    {
        menuBar()->insertMenu(insertionPoint->menuAction(), mRunMenu);
    }
    else
    {
        menuBar()->addMenu(mRunMenu);
    }

    registeredMenus().insert(QString(SuIdeWindowActionIds::RunMenu), mRunMenu);
    registerRunCommands();
    updateRunActions();
}

void SuIdeWindow::registerRunCommands()
{
    const auto registerCommand = [this](QLatin1String commandId, const QString& label, const QKeySequence& shortcut,
                                        bool isStop) -> QcwLambdaCommandHandler*
    {
        QcwCommandInfo info;
        info.id = QString(commandId);
        info.category = QStringLiteral("Run");
        info.label = label;
        info.defaultShortcut = shortcut;
        registerCommandKeepingIcon(commandRegistry, info);

        if (mRetranslating)
        {
            return nullptr;
        }
        auto* handler = new QcwLambdaCommandHandler { this };
        handler->onEnabled([this, isStop]()
        {
            if (!mRunService)
            {
                return false;
            }
            if (isStop)
            {
                return mRunService->activeRunCountForWindow(this) > 0;
            }
            return canRunDefault();
        });
        handler->onExecute([this, isStop](const QVariantMap&)
        {
            isStop ? stopRuns() : runDefault();
        });
        registerHandler(QString(commandId), handler);
        return handler;
    };

    auto* runHandler =
        registerCommand(SuRunActionIds::Run, runActionLabel(), QKeySequence(QStringLiteral("Ctrl+F5")), false);
    auto* stopHandler =
        registerCommand(SuRunActionIds::Stop, tr("&Stop Run"), QKeySequence(QStringLiteral("Shift+F5")), true);
    if (!mRetranslating)
    {
        mRunHandler = runHandler;
        mRunStopHandler = stopHandler;
    }

    if (mBuildUiEnabled)
    {
        QcwCommandInfo refreshInfo;
        refreshInfo.id = QString(SuRunActionIds::RefreshExecutables);
        refreshInfo.category = QStringLiteral("Run");
        refreshInfo.label = tr("Refresh &Executables");
        registerCommandKeepingIcon(commandRegistry, refreshInfo);

        if (!mRetranslating)
        {
            mRefreshExecutablesHandler = new QcwLambdaCommandHandler { this };
            mRefreshExecutablesHandler->onEnabled([]()
            {
                return SuServices::get<SuBuildService>() != nullptr;
            });
            mRefreshExecutablesHandler->onExecute([this](const QVariantMap&)
            {
                refreshExecutables();
            });
            registerHandler(QString(SuRunActionIds::RefreshExecutables), mRefreshExecutablesHandler);
        }
    }

    const auto registerContribution = [](QLatin1String commandId, QLatin1String groupId)
    {
        QcwContribution contribution;
        contribution.id = QString(commandId);
        contribution.target = QString(SuIdeWindowActionIds::RunMenu);
        contribution.commandId = QString(commandId);
        contribution.groupId = QString(groupId);
        contributionRegistry->registerContribution(contribution);
    };

    registerContribution(SuRunActionIds::Run, QLatin1String("run"));
    registerContribution(SuRunActionIds::Stop, QLatin1String("control"));
    if (mBuildUiEnabled)
    {
        registerContribution(SuRunActionIds::RefreshExecutables, QLatin1String("control"));
    }
}

void SuIdeWindow::attachRunService()
{
    if (mRunService)
    {
        return;
    }

    mRunService = SuServices::get<SuRunService>();
    if (!mRunService)
    {
        return;
    }

    QObject::connect(mRunService, &SuRunService::stateChanged, this, [this](const QString&, SuRunState)
    {
        updateRunActions();
    });
    QObject::connect(mRunService, &SuRunService::finished, this, [this](const SuRunResult&)
    {
        updateRunActions();
    });

    updateRunActions();
}

void SuIdeWindow::updateRunActions()
{
    for (auto* handler : { mRunHandler, mRunStopHandler, mRefreshExecutablesHandler })
    {
        if (handler)
        {
            handler->notifyStateChanged();
        }
    }
}

void SuIdeWindow::runDefault()
{
    attachRunService();

    if (!mRunService)
    {
        statusBar()->showMessage(tr("The run service is not available."), 5000);
        return;
    }

    const QString projectName = activeProjectName();
    if (projectName.isEmpty())
    {
        statusBar()->showMessage(tr("No active project."), 5000);
        return;
    }

    auto* buildService = SuServices::get<SuBuildService>();
    if (!buildService)
    {
        statusBar()->showMessage(tr("The build service is not available."), 5000);
        return;
    }

    const QList<SuBuildArtifact> artifacts = buildService->artifactsForProject(projectName);
    const SuBuildArtifact* selected = nullptr;
    for (const SuBuildArtifact& artifact : artifacts)
    {
        if ((artifact.kind == SuBuildArtifactKind::Executable || artifact.kind == SuBuildArtifactKind::Script) &&
            !artifact.isTest)
        {
            selected = &artifact;
            break;
        }
    }
    if (!selected)
    {
        statusBar()->showMessage(tr("No executable is available for %1. Build the project first.").arg(projectName),
                                 5000);
        return;
    }

    // Run always builds the owning project first, even when it was built before. An up-to-date
    // target costs one incremental build; a stale one would otherwise run the previous binary.
    const SuBuildArtifact artifact = *selected;
    statusBar()->showMessage(tr("Building %1 before running %2...").arg(projectName, artifact.targetName), 5000);
    launchGate()->buildBeforeLaunch(projectName, artifact.configurationId,
                                    [this, artifact](bool success, const QString& message)
    {
        if (!success)
        {
            statusBar()->showMessage(message, 5000);
            return;
        }
        startDefaultRun(artifact);
    });
}

void SuIdeWindow::startDefaultRun(const SuBuildArtifact& artifact)
{
    if (!mRunService)
    {
        statusBar()->showMessage(tr("The run service is not available."), 5000);
        return;
    }
    const bool interpreted = artifact.kind == SuBuildArtifactKind::Script && !artifact.runnerProgram.isEmpty();
    const QFileInfo artifactFile { artifact.path };
    const QFileInfo runnerFile { artifact.runnerProgram };
    if (!artifactFile.isFile() ||
        (interpreted ? (!runnerFile.isFile() || !runnerFile.isExecutable()) : !artifactFile.isExecutable()))
    {
        statusBar()->showMessage(tr("The executable no longer exists: %1").arg(artifact.path), 5000);
        return;
    }

    QString projectDirectory;
    if (auto* project = projectManager->getByName(artifact.projectName))
    {
        projectDirectory = project->location();
    }
    if (projectDirectory.isEmpty())
    {
        projectDirectory = QFileInfo { artifact.path }.absolutePath();
    }

    SuRunRequest request;
    request.projectName = artifact.projectName;
    request.projectDirectory = projectDirectory;
    request.targetName = artifact.targetName;
    request.executablePath = interpreted ? artifact.runnerProgram : artifact.path;
    if (interpreted)
    {
        request.arguments = artifact.runnerArguments + QStringList { artifact.path };
    }
    request.configurationId = artifact.configurationId;
    request.configurationLabel = artifact.configurationLabel;
    request.buildDirectory = artifact.buildDirectory;
    request.workingDirectory = projectDirectory;

    QString error;
    if (mRunService->start(request, this, &error).isEmpty())
    {
        statusBar()->showMessage(error.isEmpty() ? tr("The executable could not be started.") : error, 5000);
    }
}

SuBuildGate* SuIdeWindow::launchGate()
{
    if (!mLaunchGate)
    {
        mLaunchGate = new SuBuildGate { this };
    }
    mLaunchGate->setBuildService(SuServices::get<SuBuildService>());
    return mLaunchGate;
}

void SuIdeWindow::stopRuns()
{
    if (mRunService)
    {
        mRunService->terminateForWindow(this);
    }
}

void SuIdeWindow::refreshExecutables()
{
    if (auto* buildService = SuServices::get<SuBuildService>())
    {
        buildService->refreshArtifacts();
        statusBar()->showMessage(tr("Refreshing executable list..."), 5000);
    }
}

void SuIdeWindow::registerBuildCommands()
{
    const auto registerCommand = [this](QLatin1String commandId, const QString& label, const QKeySequence& shortcut,
                                        SuBuildAction action) -> QcwLambdaCommandHandler*
    {
        QcwCommandInfo info;
        info.id = QString(commandId);
        info.category = QStringLiteral("Build");
        info.label = label;
        info.defaultShortcut = shortcut;
        registerCommandKeepingIcon(commandRegistry, info);

        if (mRetranslating)
        {
            return nullptr;
        }
        auto* handler = new QcwLambdaCommandHandler { this };
        handler->onEnabled([this]
        {
            return mBuildService && !activeProjectName().isEmpty() && !isBuildRunning();
        });
        handler->onExecute([this, action](const QVariantMap&)
        {
            startBuild(action);
        });
        registerHandler(QString(commandId), handler);
        return handler;
    };

    QcwCommandInfo settingsInfo;
    settingsInfo.id = QString(SuBuildActionIds::Settings);
    settingsInfo.category = QStringLiteral("Build");
    settingsInfo.label = tr("Build &Settings...");
    settingsInfo.icon = SuIcons::icon(SuIconNames::Gear);
    registerCommandKeepingIcon(commandRegistry, settingsInfo);

    if (!mRetranslating)
    {
        mBuildSettingsHandler = new QcwLambdaCommandHandler { this };
        mBuildSettingsHandler->onEnabled([this]
        {
            return !activeProjectName().isEmpty();
        });
        mBuildSettingsHandler->onExecute([this](const QVariantMap&)
        {
            showBuildSettings();
        });
        registerHandler(QString(SuBuildActionIds::Settings), mBuildSettingsHandler);
    }

    auto* configureHandler =
        registerCommand(SuBuildActionIds::Configure, tr("&Configure"), {}, SuBuildAction::Configure);
    auto* buildHandler = registerCommand(SuBuildActionIds::Build, tr("&Build"), QKeySequence(QStringLiteral("Ctrl+B")),
                                         SuBuildAction::Build);
    auto* rebuildHandler = registerCommand(SuBuildActionIds::Rebuild, tr("&Rebuild"),
                                           QKeySequence(QStringLiteral("Ctrl+Shift+B")), SuBuildAction::Rebuild);
    auto* cleanHandler = registerCommand(SuBuildActionIds::Clean, tr("&Clean"), {}, SuBuildAction::Clean);
    if (!mRetranslating)
    {
        mConfigureHandler = configureHandler;
        mBuildHandler = buildHandler;
        mRebuildHandler = rebuildHandler;
        mCleanHandler = cleanHandler;
    }

    QcwCommandInfo stopInfo;
    stopInfo.id = QString(SuBuildActionIds::Stop);
    stopInfo.category = QStringLiteral("Build");
    stopInfo.label = tr("&Stop Build");
    stopInfo.defaultShortcut = QKeySequence(QStringLiteral("Ctrl+F2"));
    registerCommandKeepingIcon(commandRegistry, stopInfo);

    if (!mRetranslating)
    {
        mStopHandler = new QcwLambdaCommandHandler { this };
        mStopHandler->onEnabled([this]
        {
            return mBuildService && !activeProjectName().isEmpty() && isBuildRunning();
        });
        mStopHandler->onExecute([this](const QVariantMap&)
        {
            stopBuild();
        });
        registerHandler(QString(SuBuildActionIds::Stop), mStopHandler);
    }

    const auto registerContribution = [](QLatin1String commandId, QLatin1String groupId, QLatin1String before = {})
    {
        QcwContribution contribution;
        contribution.id = QString(commandId);
        contribution.target = QString(SuIdeWindowActionIds::BuildMenu);
        contribution.commandId = QString(commandId);
        contribution.groupId = QString(groupId);
        contribution.before = QString(before);
        contributionRegistry->registerContribution(contribution);
    };

    // Build Settings opens the project's build pages; it comes before every build command.
    registerContribution(SuBuildActionIds::Settings, QLatin1String("build"), SuBuildActionIds::Configure);
    // Configure runs the build system's configure step without building; put it before Build.
    registerContribution(SuBuildActionIds::Configure, QLatin1String("build"), SuBuildActionIds::Build);
    registerContribution(SuBuildActionIds::Build, QLatin1String("build"));
    registerContribution(SuBuildActionIds::Rebuild, QLatin1String("build"));
    registerContribution(SuBuildActionIds::Clean, QLatin1String("build"));
    registerContribution(SuBuildActionIds::Stop, QLatin1String("control"));
}

void SuIdeWindow::postSetupUi()
{
    SuWindow::postSetupUi();
    setupMainToolBar();

    attachBuildService();
    attachRunService();
    attachDebugService();

    if (!isRestoredFromState())
    {
        auto* creator = pluginManager->getPluginT<QcwPerspectiveCreator>(QString(defaultPerspectiveType()));
        auto* perspective = creator ? creator->create(this) : nullptr;
        if (perspective)
        {
            perspective->createInitialLayout();
            openPerspective(perspective);
        }
    }

    if (auto* editor = qobject_cast<SuEditor*>(currentView()))
    {
        rememberActiveEditor(editor);
    }
    connectCurrentViewTitle();
    updateWindowTitle();
    setWindowIcon(QIcon(":/gusu/icons/gusu.svg"));
}

void SuIdeWindow::retranslateUi()
{
    SuWindow::retranslateUi();

    if (mMainToolBar)
    {
        mMainToolBar->setWindowTitle(tr("Main"));
    }
    if (mNewMenuButton)
    {
        mNewMenuButton->setToolTip(tr("New"));
    }
    if (mRecentMenuButton)
    {
        mRecentMenuButton->setToolTip(tr("Open Recent Files"));
    }
    if (mBuildConfigurationCombo)
    {
        mBuildConfigurationCombo->setToolTip(tr("Active build configuration"));
    }
    if (mToolBarBackMenu)
    {
        mToolBarBackMenu->setTitle(tr("Back History"));
    }
    if (mToolBarForwardMenu)
    {
        mToolBarForwardMenu->setTitle(tr("Forward History"));
    }
    if (mBuildMenu)
    {
        mBuildMenu->setTitle(tr("&Build"));
    }
    if (mRunMenu)
    {
        mRunMenu->setTitle(tr("&Run"));
    }

    // Re-declare the command metadata with the newly resolved labels. The registration helpers
    // keep the handlers they already created while this flag is set, so a language switch does
    // not replace the objects that drive Build and Run.
    mRetranslating = true;
    if (mBuildUiEnabled)
    {
        registerBuildCommands();
    }
    registerRunCommands();
    mRetranslating = false;

    updateBuildActions();
    updateRunActions();
    updateWindowTitle();
}

void SuIdeWindow::attachBuildService()
{
    if (mBuildService)
    {
        return;
    }

    mBuildService = SuServices::get<SuBuildService>();
    if (!mBuildService)
    {
        return;
    }

    QObject::connect(mBuildService, &SuBuildService::stateChanged, this,
                     [this](const QString&, const QString&, SuBuildState)
    {
        updateBuildActions();
    });
    QObject::connect(mBuildService, &SuBuildService::finished, this, [this](const SuBuildResult& result)
    {
        statusBar()->showMessage(result.message, 5000);
        updateBuildActions();
    });
    // Switching the active configuration in the project Steps page refreshes the artifact
    // snapshot; the command labels follow it, so "Build (Release)" is not stale.
    QObject::connect(mBuildService, &SuBuildService::artifactsChanged, this,
                     [this](const QString& projectName, const QList<SuBuildArtifact>&)
    {
        if (projectName == activeProjectName())
        {
            updateBuildActions();
        }
    });

    updateBuildActions();
    updateRunActions();
}

QString SuIdeWindow::activeProjectName() const
{
    const auto projectNameOf = [](QcwView* view)
    {
        auto* projectView = qobject_cast<SuProjectView*>(view);
        return projectView ? projectView->currentProjectName() : QString {};
    };

    if (const QString name = projectNameOf(currentView()); !name.isEmpty())
    {
        return name;
    }

    // The project tree keeps its selection while another view (an editor, say) is current.
    // Build/Run/Configuration commands still belong to that selected project, not to the first
    // opened project in the workspace.
    for (QcwView* view : allViews())
    {
        if (const QString name = projectNameOf(view); !name.isEmpty())
        {
            return name;
        }
    }

    for (auto* project : projectManager->allProjects())
    {
        if (project && project->isOpened())
        {
            return project->name();
        }
    }

    return {};
}

void SuIdeWindow::connectCurrentViewTitle()
{
    QObject::disconnect(mProjectSelectionConnection);
    for (const QMetaObject::Connection& connection : std::as_const(mFolderTabConnections))
    {
        QObject::disconnect(connection);
    }
    mFolderTabConnections.clear();
    for (const QMetaObject::Connection& connection : std::as_const(mFolderVisibilityConnections))
    {
        QObject::disconnect(connection);
    }
    mFolderVisibilityConnections.clear();

    for (QcwTabFolder* folder : visibleFoldersOf(this))
    {
        mFolderTabConnections.append(QObject::connect(folder, &QcwTabFolder::currentChanged, this, [this](int)
        {
            updateWindowTitle();
        }));
    }
    if (QcwPerspective* perspective = currentPerspective())
    {
        if (QcwTabFolderContainer* container = perspective->folderContainer())
        {
            mFolderVisibilityConnections.append(QObject::connect(container, &QcwTabFolderContainer::folderMinimized,
                                                                 this, [this](QcwTabFolder*, Qt::ToolBarArea)
            {
                updateWindowTitle();
            }));
            mFolderVisibilityConnections.append(QObject::connect(container, &QcwTabFolderContainer::folderRestored,
                                                                 this, [this](QcwTabFolder*)
            {
                updateWindowTitle();
            }));
        }
    }

    if (auto* projectView = qobject_cast<SuProjectView*>(currentView()))
    {
        if (auto* selection = projectView->internalView() ? projectView->internalView()->selectionModel() : nullptr)
        {
            mProjectSelectionConnection = QObject::connect(selection, &QItemSelectionModel::currentRowChanged, this,
                                                           [this](const QModelIndex&, const QModelIndex&)
            {
                updateWindowTitle();
            });
        }
    }
}

void SuIdeWindow::rememberActiveEditor(SuEditor* editor)
{
    if (!editor || mLastActiveEditor == editor)
    {
        return;
    }

    QObject::disconnect(mEditorTitleConnection);
    QObject::disconnect(mEditorDestroyedConnection);
    mLastActiveEditor = editor;
    mEditorTitleConnection = QObject::connect(editor, &QWidget::windowTitleChanged, this, [this](const QString&)
    {
        updateWindowTitle();
    });
    mEditorDestroyedConnection = QObject::connect(editor, &QObject::destroyed, this, [this]()
    {
        mLastActiveEditor = nullptr;
        updateWindowTitle();
    });
}

void SuIdeWindow::updateWindowTitle()
{
    const QString applicationTitle = windowTitleText();
    const QList<QcwTabFolder*> visibleFolders = visibleFoldersOf(this);
    const QString projectName = activeProjectName();

    if (projectName != mLastActiveProjectName)
    {
        mLastActiveProjectName = projectName;
        emit activeProjectChanged(projectName);
    }

    // The title belongs to the editor that is the current tab of a visible folder, even when
    // another view has focus. Prefer the current-view editor, then the last active one while it
    // is still its folder's current tab, then any visible folder whose current tab is an editor.
    QString editorTitle;
    const auto editorOfCurrentTab = [](QcwTabFolder* folder) -> SuEditor*
    {
        return folder ? qobject_cast<SuEditor*>(folder->currentWidget()) : nullptr;
    };
    if (auto* currentEditor = qobject_cast<SuEditor*>(currentView());
        currentEditor && !currentEditor->windowTitle().isEmpty())
    {
        for (QcwTabFolder* folder : visibleFolders)
        {
            if (editorOfCurrentTab(folder) == currentEditor)
            {
                editorTitle = currentEditor->windowTitle();
                break;
            }
        }
    }
    if (editorTitle.isEmpty() && mLastActiveEditor && !mLastActiveEditor->windowTitle().isEmpty())
    {
        for (QcwTabFolder* folder : visibleFolders)
        {
            if (editorOfCurrentTab(folder) == mLastActiveEditor)
            {
                editorTitle = mLastActiveEditor->windowTitle();
                break;
            }
        }
    }
    if (editorTitle.isEmpty())
    {
        for (QcwTabFolder* folder : visibleFolders)
        {
            if (auto* editor = editorOfCurrentTab(folder); editor && !editor->windowTitle().isEmpty())
            {
                editorTitle = editor->windowTitle();
                break;
            }
        }
    }

    if (!editorTitle.isEmpty())
    {
        setWindowTitle(editorTitle + QStringLiteral(" - ") + applicationTitle);
        return;
    }

    setWindowTitle(projectName.isEmpty() ? applicationTitle : projectName + QStringLiteral(" - ") + applicationTitle);
}

void SuIdeWindow::updateBuildActions()
{
    if (!mBuildUiEnabled)
    {
        return;
    }

    updateBuildCommandLabels();
    refreshBuildConfigurationCombo();
    for (auto* handler :
         { mBuildSettingsHandler, mConfigureHandler, mBuildHandler, mRebuildHandler, mCleanHandler, mStopHandler })
    {
        if (handler)
        {
            handler->notifyStateChanged();
        }
    }
}

void SuIdeWindow::updateBuildCommandLabels()
{
    if (!mBuildService)
    {
        return;
    }

    // The menu entries and the ProjectView section are the window's own QActions, so the
    // configuration belongs in the command label: "Build (Debug)" is the same everywhere the
    // command appears (menu, context menu, command palette).
    QString suffix;
    const QString projectName = activeProjectName();
    if (!projectName.isEmpty())
    {
        QString error;
        const SuBuildRequest request = mBuildService->requestForProject(projectName, SuBuildAction::Build, &error);
        if (error.isEmpty() && !request.configuration.displayName.isEmpty())
        {
            suffix = QStringLiteral(" (%1)").arg(request.configuration.displayName);
        }
    }

    // The configuration is a property of the action text, not of the catalogue entry: writing
    // the text directly updates the menu, the ProjectView section and the command action in one
    // step, while a registerCommand() would rebuild every menu and re-sync every icon.
    const auto relabel = [this, &suffix](QLatin1String commandId, const QString& label)
    {
        if (QAction* action = commandAction(QString(commandId)))
        {
            action->setText(label + suffix);
        }
    };

    relabel(SuBuildActionIds::Configure, tr("&Configure"));
    relabel(SuBuildActionIds::Build, tr("&Build"));
    relabel(SuBuildActionIds::Rebuild, tr("&Rebuild"));
    relabel(SuBuildActionIds::Clean, tr("&Clean"));
}

void SuIdeWindow::refreshBuildConfigurationCombo()
{
    if (!mBuildConfigurationCombo)
    {
        return;
    }

    const QString projectName = activeProjectName();
    QList<SuBuildConfiguration> configurations;
    if (mBuildService && !projectName.isEmpty())
    {
        QString error;
        configurations = mBuildService->configurationsForProject(projectName, &error);
    }

    // Rebuilding the item list on every state change would close an open popup, so only
    // refill it when the project's configuration set actually differs.
    bool sameItems = configurations.size() == mBuildConfigurationCombo->count();
    for (int index = 0; sameItems && index < configurations.size(); ++index)
    {
        const SuBuildConfiguration& configuration = configurations.at(index);
        sameItems = mBuildConfigurationCombo->itemData(index).toString() == configuration.id &&
                    mBuildConfigurationCombo->itemText(index) == configuration.displayName;
    }
    if (!sameItems)
    {
        const QSignalBlocker blocker { mBuildConfigurationCombo };
        mBuildConfigurationCombo->clear();
        for (const SuBuildConfiguration& configuration : std::as_const(configurations))
        {
            mBuildConfigurationCombo->addItem(configuration.displayName, configuration.id);
        }
    }

    // configurationsForProject() lists the active configuration first.
    if (!configurations.isEmpty() && mBuildConfigurationCombo->currentIndex() != 0)
    {
        const QSignalBlocker blocker { mBuildConfigurationCombo };
        mBuildConfigurationCombo->setCurrentIndex(0);
    }
    mBuildConfigurationCombo->setEnabled(!configurations.isEmpty());
    mBuildConfigurationCombo->setToolTip(
        projectName.isEmpty() ? tr("No active project") : tr("Active build configuration of %1").arg(projectName));
}

void SuIdeWindow::showBuildSettings()
{
    SuProject* project = projectManager->getByName(activeProjectName());
    if (!project)
    {
        statusBar()->showMessage(tr("No active project."), 5000);
        return;
    }

    // The dialog hosts the project pages below the language's build-system group, so a new
    // build-system page (CMake, Cargo, ...) appears here without touching the window.
    SuProjectSettingsDialog dialog { tr("Build Settings — %1").arg(project->name()), project, buildSettingsPagePrefix(),
                                     this };
    dialog.exec();
}

bool SuIdeWindow::isBuildRunning() const
{
    const QString projectName = activeProjectName();
    const SuBuildState state = mBuildService ? mBuildService->stateForProject(projectName) : SuBuildState::Idle;
    return state == SuBuildState::Preparing || state == SuBuildState::Configuring || state == SuBuildState::Building ||
           state == SuBuildState::Cleaning || state == SuBuildState::Installing;
}

void SuIdeWindow::startBuild(SuBuildAction action)
{
    attachBuildService();

    if (!mBuildService)
    {
        statusBar()->showMessage(tr("The build service is not available."), 5000);
        return;
    }

    const QString projectName = activeProjectName();
    if (projectName.isEmpty())
    {
        statusBar()->showMessage(tr("No active project."), 5000);
        return;
    }

    QString error;
    const SuBuildRequest request = mBuildService->requestForProject(projectName, action, &error);
    if (!error.isEmpty())
    {
        // Request resolution failed before build() ran, so the service did not publish an
        // errorOccurred() for the console.
        reportBuildStartError(error, false);
        return;
    }

    if (!mBuildService->build(request, &error))
    {
        // build() publishes the same text through errorOccurred(), which the Build console
        // appends; reveal it so the reason is not hidden in a background tab.
        reportBuildStartError(error, true);
        return;
    }

    // The build's output goes to the Build console. Reveal it (restoring a minimized folder)
    // instead of leaving the user to find a hidden tab; no focus change, so the caret stays
    // in the editor.
    revealViewOfType(QString(SuConsoleTypes::BuildConsole));

    updateBuildActions();
}

void SuIdeWindow::stopBuild()
{
    if (mBuildService)
    {
        mBuildService->cancel({});
    }
}

void SuIdeWindow::reportBuildStartError(const QString& message, bool consoleHasMessage)
{
    statusBar()->showMessage(message, 10000);

    // revealViewOfType() never creates a view. When the Build console is already in the
    // perspective it is the best place for the message and build() has appended it there; when
    // it is missing (or has no message because request resolution failed), post a notification
    // so a rejected Build action cannot look like a no-op.
    if (consoleHasMessage && revealViewOfType(QString(SuConsoleTypes::BuildConsole)))
    {
        return;
    }

    QcwNotification notification;
    notification.level = QcwNotification::Level::Critical;
    notification.title = tr("Build");
    notification.text = message.toHtmlEscaped();
    notification.timeoutMs = 0;
    QcwNotificationManager::instance()->post(notification);
}

void SuIdeWindow::attachDebugService()
{
    if (mDebugService)
    {
        return;
    }

    mDebugService = SuServices::get<SuDebugService>();
    if (!mDebugService)
    {
        return;
    }

    // Switch as soon as the adapter is accepted, not only after the first stop: LLDB can spend
    // seconds loading symbols, and the Debug view's "Starting debugger..." state is the feedback
    // that the session is on its way.
    QObject::connect(mDebugService, &SuDebugService::sessionStarting, this, [this]()
    {
        if (mDebugService && mDebugService->originWindowId() == id())
        {
            showDebugPerspective();
        }
    });
}

void SuIdeWindow::showDebugPerspective()
{
    const QLatin1String debugType = debugPerspectiveType();
    if (debugType.isEmpty())
    {
        return;
    }

    for (QcwPerspective* perspective : allPerspectives())
    {
        if (perspective && perspective->type() == QString(debugType))
        {
            setCurrentPerspective(perspective->id());
            return;
        }
    }

    auto* creator = pluginManager->getPluginT<QcwPerspectiveCreator>(QString(debugType));
    if (!creator)
    {
        return;
    }
    QcwPerspective* perspective = creator->create(this);
    if (!perspective)
    {
        return;
    }
    perspective->createInitialLayout();
    openPerspective(perspective);
}

QT_END_NAMESPACE
