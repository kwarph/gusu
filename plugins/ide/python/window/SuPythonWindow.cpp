// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuPythonWindow.h"

#include "SuEditor.h"
#include "SuIconNames.h"
#include "SuIcons.h"
#include "SuIdeWindowActionIds.h"
#include "SuInterpreterStore.h"
#include "SuProject.h"
#include "SuProjectManager.h"
#include "SuPythonExecution.h"
#include "SuPythonInterpreterScanner.h"
#include "SuPythonPerspectiveTypes.h"
#include "SuPythonRunConfiguration.h"
#include "SuPythonViewTypes.h"
#include "SuRunActionIds.h"
#include "SuTextEditor.h"

#include <QcwView.h>

#include <QcwCommand.h>
#include <QcwCommandRegistry.h>
#include <QcwContribution.h>
#include <QcwContributionRegistry.h>
#include <QcwLambdaCommandHandler.h>

#include <QAction>
#include <QComboBox>
#include <QDir>
#include <QKeySequence>
#include <QLabel>
#include <QMenu>
#include <QSignalBlocker>
#include <QStatusBar>
#include <QToolBar>

#include <utility>

QT_BEGIN_NAMESPACE

namespace
{
void registerKeepingIcon(QcwCommandInfo info)
{
    if (info.icon.isNull())
    {
        if (const auto existing = commandRegistry->command(info.id); existing && !existing->icon.isNull())
        {
            info.icon = existing->icon;
        }
    }
    commandRegistry->registerCommand(info);
}

bool isPythonFile(const QString& path)
{
    return path.endsWith(QStringLiteral(".py"), Qt::CaseInsensitive) ||
           path.endsWith(QStringLiteral(".pyi"), Qt::CaseInsensitive);
}
} // namespace

SuPythonWindow::SuPythonWindow(QWidget* parent) :
    SuIdeWindow { false, parent }
{
    registerPythonCommands();
}

void SuPythonWindow::postSetupUi()
{
    SuIdeWindow::postSetupUi();

    connect(this, &SuIdeWindow::activeProjectChanged, this, [this](const QString&)
    {
        updateInterpreterSelector();
    });
    registerRunConfigurationMenu();
    updateInterpreterSelector();
}

void SuPythonWindow::retranslateUi()
{
    SuIdeWindow::retranslateUi();
    registerPythonCommands();
    if (mInterpreterLabel)
    {
        mInterpreterLabel->setText(tr("Python:"));
    }
    updateInterpreterSelector();
}

QLatin1String SuPythonWindow::defaultPerspectiveType() const
{
    return SuPythonPerspectiveTypes::Python;
}

QString SuPythonWindow::welcomeSummary() const
{
    return tr("A native Python IDE with interpreter selection, run configurations and debugpy debugging.");
}

QLatin1String SuPythonWindow::debugPerspectiveType() const
{
    return SuPythonPerspectiveTypes::PythonDebug;
}

QString SuPythonWindow::buildSettingsPagePrefix() const
{
    return QStringLiteral("python/build/systems/");
}

QString SuPythonWindow::runActionLabel() const
{
    return tr("Run Current &File");
}

bool SuPythonWindow::canRunDefault() const
{
    return activePythonEditor() != nullptr;
}

SuEditor* SuPythonWindow::activePythonEditor() const
{
    SuEditor* editor = activeEditor();
    if (!editor || editor->isSnapshot() || !isPythonFile(editor->filePath()))
    {
        return nullptr;
    }
    return editor;
}

void SuPythonWindow::runDefault()
{
    SuEditor* editor = activePythonEditor();
    if (!editor)
    {
        showStatus(tr("Open a Python file to run."));
        return;
    }

    auto* textEditor = qobject_cast<SuTextEditor*>(editor);
    if (!textEditor)
    {
        showStatus(tr("The current file is not a Python source editor."));
        return;
    }

    QString error;
    if (!SuPythonExecution::runEditorFile(this, textEditor, false, &error))
    {
        showExecutionError(error);
    }
}

void SuPythonWindow::addProfileToolBarItems(QToolBar* toolbar)
{
    buildInterpreterSelector(toolbar);
    toolbar->addSeparator();
}

void SuPythonWindow::registerPythonCommands()
{
    QcwCommandInfo runInfo;
    runInfo.id = QString(SuRunActionIds::Run);
    runInfo.category = QStringLiteral("Run");
    runInfo.label = runActionLabel();
    runInfo.defaultShortcut = QKeySequence(QStringLiteral("Ctrl+F5"));
    runInfo.icon = SuIcons::icon(SuIconNames::Play);
    registerKeepingIcon(runInfo);

    QcwCommandInfo debugInfo;
    debugInfo.id = QString(SuRunActionIds::DebugCurrentFile);
    debugInfo.category = QStringLiteral("Run");
    debugInfo.label = tr("Debug Current &File");
    debugInfo.defaultShortcut = QKeySequence(QStringLiteral("Shift+F9"));
    debugInfo.icon = SuIcons::icon(SuIconNames::Debug);
    registerKeepingIcon(debugInfo);

    QcwCommandInfo configurationsInfo;
    configurationsInfo.id = QString(SuRunActionIds::RunConfigurations);
    configurationsInfo.category = QStringLiteral("Run");
    configurationsInfo.label = tr("Run &Configurations...");
    configurationsInfo.icon = SuIcons::icon(SuIconNames::Gear);
    registerKeepingIcon(configurationsInfo);

    if (mPythonCommandsRegistered)
    {
        return;
    }

    auto* debugHandler = new QcwLambdaCommandHandler { this };
    debugHandler->onEnabled([this]()
    {
        return activePythonEditor() != nullptr;
    });
    debugHandler->onExecute([this](const QVariantMap&)
    {
        SuEditor* editor = activePythonEditor();
        auto* textEditor = qobject_cast<SuTextEditor*>(editor);
        if (!textEditor)
        {
            showStatus(tr("Open a Python file to debug."));
            return;
        }
        QString error;
        if (!SuPythonExecution::runEditorFile(this, textEditor, true, &error))
        {
            showExecutionError(error);
            return;
        }
        showStatus(tr("Starting debugger..."));
    });
    registerHandler(QString(SuRunActionIds::DebugCurrentFile), debugHandler);

    auto* configurationsHandler = new QcwLambdaCommandHandler { this };
    configurationsHandler->onEnabled([]()
    {
        return true;
    });
    configurationsHandler->onExecute([this](const QVariantMap&)
    {
        if (!revealViewOfType(QString(SuPythonViewTypes::RunConfigurations)))
        {
            showStatus(tr("The Python run configurations view is not available."));
        }
    });
    registerHandler(QString(SuRunActionIds::RunConfigurations), configurationsHandler);

    const auto contribute = [](QLatin1String commandId, QLatin1String groupId)
    {
        QcwContribution contribution;
        contribution.id = QString(commandId);
        contribution.target = QString(SuIdeWindowActionIds::RunMenu);
        contribution.commandId = QString(commandId);
        contribution.groupId = QString(groupId);
        contributionRegistry->registerContribution(contribution);
    };
    contribute(SuRunActionIds::DebugCurrentFile, QLatin1String("run"));
    contribute(SuRunActionIds::RunConfigurations, QLatin1String("control"));

    mPythonCommandsRegistered = true;
}

void SuPythonWindow::registerRunConfigurationMenu()
{
    QMenu* runMenu = menu(QString(SuIdeWindowActionIds::RunMenu));
    if (!runMenu)
    {
        return;
    }
    connect(runMenu, &QMenu::aboutToShow, this, [this]()
    {
        fillRunConfigurationMenu();
    });
}

void SuPythonWindow::fillRunConfigurationMenu()
{
    QMenu* runMenu = menu(QString(SuIdeWindowActionIds::RunMenu));
    if (!runMenu)
    {
        return;
    }

    for (const QPointer<QAction>& tracked : std::as_const(mSavedConfigurationActions))
    {
        if (tracked)
        {
            runMenu->removeAction(tracked);
            delete tracked.data();
        }
    }
    mSavedConfigurationActions.clear();

    SuProject* project = projectManager->getByName(activeProjectName());
    if (!project)
    {
        return;
    }
    const QList<SuPythonRunConfiguration> configurations = SuPythonRunConfigurationStore::configurations(project);
    if (configurations.isEmpty())
    {
        return;
    }

    QAction* separator = runMenu->addSeparator();
    mSavedConfigurationActions.append(separator);
    const QString projectName = project->name();
    for (const SuPythonRunConfiguration& configuration : configurations)
    {
        auto* action =
            new QAction { SuIcons::icon(SuIconNames::Play), tr("Run '%1'").arg(configuration.displayName()), runMenu };
        action->setToolTip(configuration.targetText());
        connect(action, &QAction::triggered, this, [this, projectName, configuration]()
        {
            SuProject* owner = projectManager->getByName(projectName);
            if (!owner)
            {
                showStatus(tr("The project is no longer open."));
                return;
            }
            QString error;
            if (SuPythonExecution::startRun(this, owner, configuration, &error).isEmpty())
            {
                showExecutionError(error);
            }
        });
        runMenu->addAction(action);
        mSavedConfigurationActions.append(action);
    }
}

void SuPythonWindow::buildInterpreterSelector(QToolBar* toolbar)
{
    if (mInterpreterCombo || !toolbar)
    {
        return;
    }

    mInterpreterLabel = new QLabel { tr("Python:"), toolbar };
    mInterpreterLabel->setObjectName(QStringLiteral("pythonInterpreterLabel"));
    mInterpreterCombo = new QComboBox { toolbar };
    mInterpreterCombo->setObjectName(QStringLiteral("pythonInterpreterSelector"));
    mInterpreterCombo->setAccessibleName(tr("Python interpreter"));
    mInterpreterCombo->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    mInterpreterCombo->setMinimumContentsLength(14);
    mInterpreterCombo->setMaximumWidth(360);
    toolbar->addWidget(mInterpreterLabel);
    toolbar->addWidget(mInterpreterCombo);
    connect(mInterpreterCombo, &QComboBox::activated, this, [this](int index)
    {
        interpreterSelected(index);
    });
}

void SuPythonWindow::updateInterpreterSelector()
{
    if (!mInterpreterCombo)
    {
        return;
    }

    SuProject* project = projectManager->getByName(activeProjectName());
    const QSignalBlocker blocker { mInterpreterCombo };
    mInterpreterCombo->clear();
    if (!project)
    {
        mInterpreterCombo->addItem(tr("No active project"), QString());
        mInterpreterCombo->setEnabled(false);
        mInterpreterCombo->setToolTip(tr("Open a Python project to choose its interpreter"));
        return;
    }

    QList<SuInterpreterEntry> entries = SuInterpreterStore::entries(QStringLiteral("python"));
    const QString directory = QDir::cleanPath(project->location());
    if (entries.isEmpty() && directory != mScannedProjectDirectory)
    {
        entries = SuPythonInterpreterScanner::scan(directory);
        mScannedProjectDirectory = directory;
        if (!entries.isEmpty())
        {
            SuInterpreterStore::setEntries(QStringLiteral("python"), entries);
        }
    }

    mInterpreterCombo->addItem(tr("Auto (project environment)"), QString());
    for (const SuInterpreterEntry& entry : std::as_const(entries))
    {
        mInterpreterCombo->addItem(entry.name, entry.id);
        mInterpreterCombo->setItemData(mInterpreterCombo->count() - 1, entry.executable, Qt::ToolTipRole);
    }

    const QString selected = project->settingValue(QStringLiteral("build/python/defaultToolchain")).toString();
    int index = selected.isEmpty() ? 0 : mInterpreterCombo->findData(selected);
    if (index < 0)
    {
        index = mInterpreterCombo->count();
        mInterpreterCombo->addItem(tr("Missing interpreter"), selected);
    }
    mInterpreterCombo->setCurrentIndex(index);
    mInterpreterCombo->setEnabled(true);
    mInterpreterCombo->setToolTip(tr("Python interpreter for %1").arg(project->name()));
}

void SuPythonWindow::interpreterSelected(int index)
{
    SuProject* project = projectManager->getByName(activeProjectName());
    if (!project || !mInterpreterCombo || index < 0)
    {
        return;
    }

    const QString interpreterId = mInterpreterCombo->itemData(index).toString();
    if (!project->setSettingValue(QStringLiteral("build/python/defaultToolchain"), interpreterId))
    {
        showExecutionError(tr("The Python interpreter selection could not be saved."));
        updateInterpreterSelector();
        return;
    }
    if (QcwView* runs = viewOfType(QString(SuPythonViewTypes::RunConfigurations)))
    {
        QMetaObject::invokeMethod(runs, "refresh");
    }
    showStatus(interpreterId.isEmpty() ? tr("Python interpreter: auto") :
                                         tr("Python interpreter: %1").arg(mInterpreterCombo->itemText(index)));
}

void SuPythonWindow::showExecutionError(const QString& error)
{
    showStatus(error.isEmpty() ? tr("The Python target could not be started.") : error);
}

void SuPythonWindow::showStatus(const QString& message)
{
    statusBar()->showMessage(message, 5000);
}

QT_END_NAMESPACE
