// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuCppWindow.h"
#include "SuCppPerspectiveTypes.h"
#include "SuCppWindowActionIds.h"
#include "SuConsoleTypes.h"
#include "SuCppNewFileDialog.h"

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
#include <QcwTopicService.h>
#include <QcwWindowActionIds.h>

#include <QComboBox>
#include <QDir>
#include <QFileInfo>
#include <QKeySequence>
#include <QMenu>
#include <QMenuBar>
#include <QStatusBar>
#include <QToolBar>
#include <QToolButton>
#include <QTimer>

QT_BEGIN_NAMESPACE

namespace
{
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

SuCppWindow::SuCppWindow(QWidget* parent) :
    SuIdeWindow { parent }
{
    registerSwitchHeaderSourceCommand();
    setupNewItemCommands();
}

void SuCppWindow::retranslateUi()
{
    SuIdeWindow::retranslateUi();
    registerSwitchHeaderSourceCommand();

    mRetranslating = true;
    setupNewItemCommands();
    mRetranslating = false;
}

QLatin1String SuCppWindow::defaultPerspectiveType() const
{
    return SuCppPerspectiveTypes::Cpp;
}

QString SuCppWindow::welcomeSummary() const
{
    return tr("A native C/C++ IDE with CMake, Meson and Make projects, clangd and GDB/LLDB.");
}

QLatin1String SuCppWindow::debugPerspectiveType() const
{
    return SuCppPerspectiveTypes::CppDebug;
}

QString SuCppWindow::buildSettingsPagePrefix() const
{
    return QStringLiteral("cpp/build/systems/");
}

void SuCppWindow::registerSwitchHeaderSourceCommand()
{
    QcwCommandInfo info;
    info.id = QString(SuNavigateActionIds::SwitchHeaderSource);
    info.category = QString(SuNavigateActionIds::NavigateMenu);
    info.label = tr("Switch &Header/Source");
    info.description = tr("Open the C/C++ header or source file that belongs to the current file");
    info.defaultShortcut = QKeySequence { Qt::CTRL | Qt::Key_Tab };
    registerCommandKeepingIcon(commandRegistry, info);

    // SuWindow owns the Navigate menu and its common commands; this one is C++-specific and is
    // slotted between Go to Line and Back, the position the old C++ window used.
    QcwContribution contribution;
    contribution.id = QStringLiteral("gusu/Navigate/switchHeaderSource");
    contribution.target = QString(SuNavigateActionIds::NavigateMenu);
    contribution.commandId = QString(SuNavigateActionIds::SwitchHeaderSource);
    contribution.groupId = QStringLiteral("navigate");
    contribution.after = QString(SuNavigateActionIds::GoToLine);
    contribution.before = QString(SuNavigateActionIds::Back);
    contributionRegistry->registerContribution(contribution);
}

void SuCppWindow::setupNewItemCommands()
{
    const auto registerCommand = [this](QLatin1String commandId, const QString& label, const QString& description)
    {
        QcwCommandInfo info;
        info.id = QString(commandId);
        info.category = QString(QcwWindowActionIds::MenuFile);
        info.label = label;
        info.description = description;
        registerCommandKeepingIcon(commandRegistry, info);
    };

    registerCommand(SuCppWindowActionIds::NewCppClassCommand, tr("C++ &Class..."),
                    tr("Create a C++ class with its header and source file"));
    registerCommand(SuCppWindowActionIds::NewCppHeaderCommand, tr("C/C++ &Header File..."),
                    tr("Create a C/C++ header file from the header template"));
    registerCommand(SuCppWindowActionIds::NewCppSourceCommand, tr("C/C++ &Source File..."),
                    tr("Create a C/C++ source file from the source template"));

    // Append after the generic File/Folder entries SuWindow contributes, in menu order.
    const auto registerContribution = [this](QLatin1String contributionId, QLatin1String commandId, QLatin1String after)
    {
        QcwContribution contribution;
        contribution.id = QString(contributionId);
        contribution.target = QString(SuWindowActionIds::NewMenu);
        contribution.commandId = QString(commandId);
        contribution.groupId = QStringLiteral("file-new");
        contribution.after = QString(after);
        contributionRegistry->registerContribution(contribution);
    };

    registerContribution(SuCppWindowActionIds::NewCppClassContribution, SuCppWindowActionIds::NewCppClassCommand,
                         SuWindowActionIds::NewFolderContribution);
    registerContribution(SuCppWindowActionIds::NewCppHeaderContribution, SuCppWindowActionIds::NewCppHeaderCommand,
                         SuCppWindowActionIds::NewCppClassContribution);
    registerContribution(SuCppWindowActionIds::NewCppSourceContribution, SuCppWindowActionIds::NewCppSourceCommand,
                         SuCppWindowActionIds::NewCppHeaderContribution);

    if (mRetranslating)
    {
        return;
    }

    const auto addHandler = [this](QLatin1String commandId, SuCppNewFile::Kind kind)
    {
        auto* handler = new QcwLambdaCommandHandler { this };
        handler->onExecute([this, kind](const QVariantMap&)
        {
            createNewCppFile(kind);
        });
        registerHandler(QString(commandId), handler);
    };

    addHandler(SuCppWindowActionIds::NewCppClassCommand, SuCppNewFile::Kind::Class);
    addHandler(SuCppWindowActionIds::NewCppHeaderCommand, SuCppNewFile::Kind::Header);
    addHandler(SuCppWindowActionIds::NewCppSourceCommand, SuCppNewFile::Kind::Source);
}

QString SuCppWindow::newFileDefaultDirectory() const
{
    // A folder selected in the project tree wins: File > New is also reachable from that tree's
    // context menu, where "new file here" means the selected folder, not the file being edited.
    if (auto* projectView = qobject_cast<SuProjectView*>(currentView()))
    {
        const QString directory = projectView->targetDirectory();
        if (!directory.isEmpty())
        {
            return directory;
        }
    }

    // Otherwise the file the user is looking at is where a new file most likely belongs; the
    // payload only carries the path, so no editor object is needed (and none is cached).
    if (auto* topics = topicService())
    {
        const QVariantMap payload = topics->current(QString(SuSelectionKeys::CurrentEditorTopic));
        const QString path = payload.value(SuSelectionKeys::Path).toString();
        if (!path.isEmpty() && QFileInfo { path }.isFile())
        {
            return QFileInfo { path }.absolutePath();
        }
    }

    const QString projectName = activeProjectName();
    if (!projectName.isEmpty())
    {
        if (auto* project = projectManager->allProjects().value(projectName))
        {
            return project->location();
        }
    }

    return QDir::homePath();
}

QString SuCppWindow::projectNameForDirectory(const QString& directory) const
{
    const auto* project = projectManager->containingProject(directory);
    return project ? project->name() : QString {};
}

void SuCppWindow::createNewCppFile(SuCppNewFile::Kind kind)
{
    SuCppNewFileDialog dialog { kind, newFileDefaultDirectory(), this };
    if (dialog.exec() != QDialog::Accepted)
    {
        return;
    }

    const auto outcome = SuCppNewFile::create(kind, dialog.directory(), dialog.name(), dialog.namespaceName(),
                                              projectNameForDirectory(dialog.directory()));
    if (!outcome.ok())
    {
        QcwNotification notification;
        notification.level = QcwNotification::Level::Warning;
        notification.title = tr("New File");
        notification.text = outcome.error;
        QcwNotificationManager::instance()->post(notification);
        return;
    }

    // The build file follows the created files before the tabs open, so a class pair and its
    // CMakeLists.txt entry appear together (project-cmake-sync-design.md).
    if (auto* sync = SuServices::get<SuProjectBuildFileSync>())
    {
        sync->pathsCreated(outcome.paths);
    }

    // Open what was created: the class pair leaves the source current, which is the half the
    // user is about to fill in.
    if (auto* service = SuServices::get<SuEditorService>())
    {
        for (const QString& path : outcome.paths)
        {
            service->openFile(this, path);
        }
    }
}

QT_END_NAMESPACE
