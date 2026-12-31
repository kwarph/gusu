// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuPythonRunConfigurationsView.h"

#include "SuIconNames.h"
#include "SuIcons.h"
#include "SuInterpreterStore.h"
#include "SuItemViewDefaults.h"
#include "SuProject.h"
#include "SuProjectManager.h"
#include "SuProjectView.h"
#include "SuPythonExecution.h"
#include "SuPythonRunConfiguration.h"
#include "SuPythonRunConfigurationDialog.h"
#include "SuRunActionIds.h"

#include <QcwWindow.h>

#include <QAction>
#include <QHeaderView>
#include <QItemSelectionModel>
#include <QMenu>
#include <QMessageBox>
#include <QStatusBar>
#include <QToolBar>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QVBoxLayout>

#include <utility>

QT_BEGIN_NAMESPACE

namespace
{
constexpr int ConfigurationIdRole = Qt::UserRole;
}

SuPythonRunConfigurationsView::SuPythonRunConfigurationsView(QWidget* parent) :
    QcwView { parent }
{
    setObjectName(QStringLiteral("pythonRunConfigurationsView"));
    buildUi();
    buildActions();

    connect(mTree, &QTreeWidget::itemSelectionChanged, this, [this]()
    {
        updateActions();
    });
    connect(mTree, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem*, int)
    {
        runSelected(false);
    });
    connect(mTree, &QWidget::customContextMenuRequested, this, [this](const QPoint& position)
    {
        showContextMenu(position);
    });

    auto* manager = SuProjectManager::instance();
    if (manager)
    {
        connect(manager, &SuProjectManager::projectOpened, this, [this](const QString&)
        {
            if (isVisible())
            {
                refresh();
            }
        });
        connect(manager, &SuProjectManager::projectAdded, this, [this](const QString&)
        {
            if (isVisible())
            {
                refresh();
            }
        });
        connect(manager, &SuProjectManager::projectClosed, this, [this](const QString&)
        {
            if (isVisible())
            {
                refresh();
            }
        });
        connect(manager, &SuProjectManager::projectRemoved, this, [this](const QString&)
        {
            if (isVisible())
            {
                refresh();
            }
        });
        connect(manager, &SuProjectManager::projectRenamed, this, [this](const QString&, const QString&)
        {
            if (isVisible())
            {
                refresh();
            }
        });
        connect(manager, &SuProjectManager::projectRelocated, this, [this](const QString&, const QString&)
        {
            if (isVisible())
            {
                refresh();
            }
        });
    }
}

QToolBar* SuPythonRunConfigurationsView::topRightToolBar() const
{
    return mToolBar;
}

void SuPythonRunConfigurationsView::buildUi()
{
    mTree = new QTreeWidget { this };
    mTree->setObjectName(QStringLiteral("pythonRunConfigurationsTree"));
    mTree->setColumnCount(4);
    mTree->setHeaderLabels({ tr("Name"), tr("Kind"), tr("Target"), tr("Interpreter") });
    mTree->setRootIsDecorated(false);
    mTree->setUniformRowHeights(true);
    mTree->setSelectionMode(QAbstractItemView::SingleSelection);
    mTree->setContextMenuPolicy(Qt::CustomContextMenu);
    mTree->setSortingEnabled(true);
    mTree->setAccessibleName(tr("Python run configurations"));
    mTree->setFrameShape(QFrame::NoFrame);
    SuItemViewDefaults::apply(mTree, this);
    mTree->header()->setStretchLastSection(true);

    auto* layout = new QVBoxLayout { this };
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addWidget(mTree);
}

void SuPythonRunConfigurationsView::buildActions()
{
    const auto makeAction =
        [this](const QString& objectName, const QIcon& icon, const QString& text, const QString& toolTip)
    {
        auto* action = new QAction { icon, text, this };
        action->setObjectName(objectName);
        action->setToolTip(toolTip);
        action->setStatusTip(toolTip);
        return action;
    };

    mRunAction = makeAction(QStringLiteral("pythonRunConfigurationsRun"), SuIcons::icon(SuIconNames::Play), tr("Run"),
                            tr("Run the selected configuration"));
    mDebugAction = makeAction(QStringLiteral("pythonRunConfigurationsDebug"), SuIcons::icon(SuIconNames::Debug),
                              tr("Debug"), tr("Debug the selected configuration"));
    mRunCurrentAction =
        makeAction(QStringLiteral("pythonRunConfigurationsRunCurrent"), SuIcons::icon(SuIconNames::Play),
                   tr("Run Current File"), tr("Run the current Python file"));
    mDebugCurrentAction =
        makeAction(QStringLiteral("pythonRunConfigurationsDebugCurrent"), SuIcons::icon(SuIconNames::Debug),
                   tr("Debug Current File"), tr("Debug the current Python file"));
    mAddAction = makeAction(QStringLiteral("pythonRunConfigurationsAdd"), SuIcons::icon(SuIconNames::Add), tr("Add..."),
                            tr("Add a Python run configuration"));
    mEditAction = makeAction(QStringLiteral("pythonRunConfigurationsEdit"), SuIcons::icon(SuIconNames::Edit),
                             tr("Edit..."), tr("Edit the selected configuration"));
    mRemoveAction = makeAction(QStringLiteral("pythonRunConfigurationsRemove"), SuIcons::icon(SuIconNames::Remove),
                               tr("Remove"), tr("Remove the selected configuration"));

    connect(mRunAction, &QAction::triggered, this, [this]()
    {
        runSelected(false);
    });
    connect(mDebugAction, &QAction::triggered, this, [this]()
    {
        runSelected(true);
    });
    connect(mRunCurrentAction, &QAction::triggered, this, [this]()
    {
        runCurrentFile(false);
    });
    connect(mDebugCurrentAction, &QAction::triggered, this, [this]()
    {
        runCurrentFile(true);
    });
    connect(mAddAction, &QAction::triggered, this, &SuPythonRunConfigurationsView::addConfiguration);
    connect(mEditAction, &QAction::triggered, this, &SuPythonRunConfigurationsView::editSelected);
    connect(mRemoveAction, &QAction::triggered, this, &SuPythonRunConfigurationsView::removeSelected);

    mToolBar = new QToolBar { this };
    mToolBar->setObjectName(QStringLiteral("pythonRunConfigurationsToolBar"));
    mToolBar->setIconSize(QSize(16, 16));
    mToolBar->setToolButtonStyle(Qt::ToolButtonIconOnly);
    mToolBar->setMovable(false);
    mToolBar->setFloatable(false);
    mToolBar->addAction(mRunAction);
    mToolBar->addAction(mDebugAction);
    mToolBar->addSeparator();
    mToolBar->addAction(mRunCurrentAction);
    mToolBar->addAction(mDebugCurrentAction);
    mToolBar->addSeparator();
    mToolBar->addAction(mAddAction);
    mToolBar->addAction(mEditAction);
    mToolBar->addAction(mRemoveAction);
    mToolBar->setVisible(false);
}

void SuPythonRunConfigurationsView::showEvent(QShowEvent* event)
{
    QcwView::showEvent(event);
    attachToWindow();
    refresh();
}

void SuPythonRunConfigurationsView::attachToWindow()
{
    QcwWindow* window = owningWindow();
    if (window == mAttachedWindow)
    {
        return;
    }

    for (const QMetaObject::Connection& connection : std::as_const(mWindowConnections))
    {
        QObject::disconnect(connection);
    }
    mWindowConnections.clear();
    mAttachedWindow = window;

    if (window)
    {
        mWindowConnections.append(connect(window, &QcwWindow::currentViewChanged, this, [this](QcwView*)
        {
            if (isVisible())
            {
                attachProjectViews();
                refresh();
            }
        }));
    }
    attachProjectViews();
}

void SuPythonRunConfigurationsView::attachProjectViews()
{
    for (const QMetaObject::Connection& connection : std::as_const(mProjectViewConnections))
    {
        QObject::disconnect(connection);
    }
    mProjectViewConnections.clear();

    QcwWindow* window = mAttachedWindow;
    if (!window)
    {
        return;
    }
    for (QcwView* view : window->allViews())
    {
        auto* projectView = qobject_cast<SuProjectView*>(view);
        if (!projectView || !projectView->internalView() || !projectView->internalView()->selectionModel())
        {
            continue;
        }
        mProjectViewConnections.append(connect(projectView->internalView()->selectionModel(),
                                               &QItemSelectionModel::currentRowChanged, this,
                                               [this](const QModelIndex&, const QModelIndex&)
        {
            if (isVisible())
            {
                refresh();
            }
        }));
    }
}

SuProject* SuPythonRunConfigurationsView::activeProject() const
{
    SuProjectManager* manager = SuProjectManager::instance();
    if (!manager)
    {
        return nullptr;
    }

    const auto nameOf = [](QcwView* view)
    {
        auto* projectView = qobject_cast<SuProjectView*>(view);
        return projectView ? projectView->currentProjectName() : QString {};
    };

    QcwWindow* window = owningWindow();
    if (window)
    {
        if (const QString name = nameOf(window->currentView()); !name.isEmpty())
        {
            return manager->getByName(name);
        }
        for (QcwView* view : window->allViews())
        {
            if (const QString name = nameOf(view); !name.isEmpty())
            {
                return manager->getByName(name);
            }
        }
    }
    for (SuProject* project : manager->allProjects())
    {
        if (project && project->isOpened())
        {
            return project;
        }
    }
    return nullptr;
}

QString SuPythonRunConfigurationsView::selectedConfigurationId() const
{
    QTreeWidgetItem* item = mTree ? mTree->currentItem() : nullptr;
    return item ? item->data(0, ConfigurationIdRole).toString() : QString {};
}

void SuPythonRunConfigurationsView::selectConfiguration(const QString& id)
{
    if (!mTree || id.isEmpty())
    {
        return;
    }
    for (int index = 0; index < mTree->topLevelItemCount(); ++index)
    {
        QTreeWidgetItem* item = mTree->topLevelItem(index);
        if (item->data(0, ConfigurationIdRole).toString() == id)
        {
            mTree->setCurrentItem(item);
            item->setSelected(true);
            mTree->scrollToItem(item);
            break;
        }
    }
}

void SuPythonRunConfigurationsView::refresh()
{
    if (!mTree)
    {
        return;
    }
    const QString selected = selectedConfigurationId();
    SuProject* project = activeProject();
    mTree->clear();
    if (!project)
    {
        updateActions();
        return;
    }

    for (const SuPythonRunConfiguration& configuration : SuPythonRunConfigurationStore::configurations(project))
    {
        auto* item = new QTreeWidgetItem { mTree };
        item->setData(0, ConfigurationIdRole, configuration.id);
        item->setText(0, configuration.displayName());
        item->setText(1, configuration.isScript() ? tr("Script") : tr("Module"));
        item->setText(2, configuration.targetText());
        item->setToolTip(2, configuration.targetText());

        if (!configuration.interpreterId.isEmpty())
        {
            const SuInterpreterEntry entry =
                SuInterpreterStore::entry(QStringLiteral("python"), configuration.interpreterId);
            item->setText(3, entry.isValid() ? entry.name : tr("Missing interpreter"));
        }
        else
        {
            const QString selectedId =
                project->settingValue(QStringLiteral("build/python/defaultToolchain")).toString();
            const SuInterpreterEntry entry = selectedId.isEmpty() ?
                                                 SuInterpreterEntry {} :
                                                 SuInterpreterStore::entry(QStringLiteral("python"), selectedId);
            item->setText(3, entry.isValid() ? entry.name : tr("Auto (project environment)"));
        }
    }
    mTree->resizeColumnToContents(0);
    mTree->resizeColumnToContents(1);
    mTree->resizeColumnToContents(2);
    mTree->resizeColumnToContents(3);
    if (!selected.isEmpty())
    {
        selectConfiguration(selected);
    }
    if (!mTree->currentItem() && mTree->topLevelItemCount() > 0)
    {
        mTree->setCurrentItem(mTree->topLevelItem(0));
    }
    updateActions();
}

void SuPythonRunConfigurationsView::updateActions()
{
    SuProject* project = activeProject();
    const bool hasSelection = project && !selectedConfigurationId().isEmpty();
    mAddAction->setEnabled(project != nullptr);
    mEditAction->setEnabled(hasSelection);
    mRemoveAction->setEnabled(hasSelection);
    mRunAction->setEnabled(hasSelection);
    mDebugAction->setEnabled(hasSelection);

    QcwWindow* window = owningWindow();
    mRunCurrentAction->setEnabled(window && window->isCommandEnabled(QString(SuRunActionIds::Run)));
    mDebugCurrentAction->setEnabled(window && window->isCommandEnabled(QString(SuRunActionIds::DebugCurrentFile)));
}

void SuPythonRunConfigurationsView::addConfiguration()
{
    SuProject* project = activeProject();
    if (!project)
    {
        showStatus(tr("No active Python project."));
        return;
    }
    SuPythonRunConfigurationDialog dialog { project, SuPythonRunConfiguration {}, this };
    if (dialog.exec() != QDialog::Accepted)
    {
        return;
    }
    SuPythonRunConfiguration configuration = dialog.configuration();
    if (!SuPythonRunConfigurationStore::put(project, &configuration))
    {
        showStatus(tr("The run configuration could not be saved."));
        return;
    }
    refresh();
    selectConfiguration(configuration.id);
    showStatus(tr("Run configuration saved."));
}

void SuPythonRunConfigurationsView::editSelected()
{
    SuProject* project = activeProject();
    const QString id = selectedConfigurationId();
    if (!project || id.isEmpty())
    {
        return;
    }
    SuPythonRunConfiguration configuration = SuPythonRunConfigurationStore::configuration(project, id);
    if (configuration.id.isEmpty())
    {
        return;
    }
    SuPythonRunConfigurationDialog dialog { project, configuration, this };
    if (dialog.exec() != QDialog::Accepted)
    {
        return;
    }
    configuration = dialog.configuration();
    if (!SuPythonRunConfigurationStore::put(project, &configuration))
    {
        showStatus(tr("The run configuration could not be saved."));
        return;
    }
    refresh();
    selectConfiguration(configuration.id);
}

void SuPythonRunConfigurationsView::removeSelected()
{
    SuProject* project = activeProject();
    const QString id = selectedConfigurationId();
    if (!project || id.isEmpty())
    {
        return;
    }
    const SuPythonRunConfiguration configuration = SuPythonRunConfigurationStore::configuration(project, id);
    const QString name = configuration.id.isEmpty() ? id : configuration.displayName();
    if (QMessageBox::question(this, tr("Remove Run Configuration"),
                              tr("Remove the run configuration '%1'?").arg(name)) != QMessageBox::Yes)
    {
        return;
    }
    if (!SuPythonRunConfigurationStore::remove(project, id))
    {
        showStatus(tr("The run configuration could not be removed."));
        return;
    }
    refresh();
}

void SuPythonRunConfigurationsView::runSelected(bool debug)
{
    SuProject* project = activeProject();
    const QString id = selectedConfigurationId();
    if (!project || id.isEmpty())
    {
        showStatus(tr("Select a run configuration first."));
        return;
    }
    const SuPythonRunConfiguration configuration = SuPythonRunConfigurationStore::configuration(project, id);
    if (!configuration.isValid())
    {
        showStatus(tr("The run configuration is no longer valid."));
        return;
    }
    QString error;
    if (debug)
    {
        if (!SuPythonExecution::startDebug(this, project, configuration, &error))
        {
            showStatus(error.isEmpty() ? tr("The debug session could not be started.") : error);
            return;
        }
        showStatus(tr("Starting debugger..."));
    }
    else if (SuPythonExecution::startRun(this, project, configuration, &error).isEmpty())
    {
        showStatus(error.isEmpty() ? tr("The run could not be started.") : error);
    }
}

void SuPythonRunConfigurationsView::runCurrentFile(bool debug)
{
    QcwWindow* window = owningWindow();
    if (!window)
    {
        return;
    }
    window->executeCommand(QString(debug ? SuRunActionIds::DebugCurrentFile : SuRunActionIds::Run));
}

void SuPythonRunConfigurationsView::showContextMenu(const QPoint& position)
{
    QMenu menu { this };
    menu.addAction(mRunAction);
    menu.addAction(mDebugAction);
    menu.addSeparator();
    menu.addAction(mEditAction);
    menu.addAction(mRemoveAction);
    menu.addSeparator();
    menu.addAction(mRunCurrentAction);
    menu.addAction(mDebugCurrentAction);
    menu.exec(mTree->viewport()->mapToGlobal(position));
}

void SuPythonRunConfigurationsView::retranslateUi()
{
    QcwView::retranslateUi();
    mTree->setHeaderLabels({ tr("Name"), tr("Kind"), tr("Target"), tr("Interpreter") });
    mTree->setAccessibleName(tr("Python run configurations"));
    mRunAction->setText(tr("Run"));
    mRunAction->setToolTip(tr("Run the selected configuration"));
    mDebugAction->setText(tr("Debug"));
    mDebugAction->setToolTip(tr("Debug the selected configuration"));
    mRunCurrentAction->setText(tr("Run Current File"));
    mRunCurrentAction->setToolTip(tr("Run the current Python file"));
    mDebugCurrentAction->setText(tr("Debug Current File"));
    mDebugCurrentAction->setToolTip(tr("Debug the current Python file"));
    mAddAction->setText(tr("Add..."));
    mAddAction->setToolTip(tr("Add a Python run configuration"));
    mEditAction->setText(tr("Edit..."));
    mEditAction->setToolTip(tr("Edit the selected configuration"));
    mRemoveAction->setText(tr("Remove"));
    mRemoveAction->setToolTip(tr("Remove the selected configuration"));
    refresh();
}

void SuPythonRunConfigurationsView::showStatus(const QString& message)
{
    if (QcwWindow* window = owningWindow())
    {
        window->statusBar()->showMessage(message, 5000);
    }
}

QT_END_NAMESPACE
