// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// Workspace layout: name rules, directory creation, listing, project files, lock and settings.

#include "SuWorkspace.h"
#include "SuWorkspaceLock.h"
#include "SuWorkspacePaths.h"
#include "SuWorkspaceSettings.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QTextStream>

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

const SuWorkspaceProject* findProject(const QList<SuWorkspaceProject>& projects, const QString& name)
{
    for (const SuWorkspaceProject& project : projects)
    {
        if (project.name == name)
        {
            return &project;
        }
    }
    return nullptr;
}

} // namespace

int main(int argc, char** argv)
{
    QCoreApplication app { argc, argv };
    QCoreApplication::setApplicationName(QStringLiteral("gusu-workspace-test"));
    QCoreApplication::setOrganizationName(QStringLiteral("gusu"));
    QCoreApplication::setOrganizationDomain(QStringLiteral("gusu.dev"));

    QString error;
    check(SuWorkspacePaths::isValidName(QStringLiteral("demo"), &error), QStringLiteral("plain name is valid"));
    check(!SuWorkspacePaths::isValidName(QString(), &error), QStringLiteral("empty name is rejected"));
    check(!SuWorkspacePaths::isValidName(QStringLiteral(".hidden"), &error),
          QStringLiteral("dot-prefixed name is rejected"));
    check(!SuWorkspacePaths::isValidName(QStringLiteral("workspaces"), &error),
          QStringLiteral("legacy name is reserved"));
    check(!SuWorkspacePaths::isValidName(QStringLiteral("perspectives"), &error),
          QStringLiteral("perspectives name is reserved"));
    check(!SuWorkspacePaths::isValidName(QStringLiteral("with space"), &error),
          QStringLiteral("whitespace is rejected"));
    check(!SuWorkspacePaths::isValidName(QStringLiteral("a/b"), &error), QStringLiteral("separator is rejected"));

    const QString workspaceName =
        QStringLiteral("workspace-test-%1").arg(QCoreApplication::applicationPid());
    const QString workspacePath = SuWorkspacePaths::pathFor(workspaceName);
    check(SuWorkspacePaths::ensure(workspaceName, &error), QStringLiteral("workspace is created: %1").arg(error));
    check(QFileInfo { SuWorkspacePaths::metadataDirectory(workspaceName) }.isDir(),
          QStringLiteral("metadata directory exists"));
    check(QFileInfo { SuWorkspacePaths::projectsDirectory(workspaceName) }.isDir(),
          QStringLiteral("projects directory exists"));

    const QStringList names = SuWorkspacePaths::list();
    check(names.contains(workspaceName), QStringLiteral("created workspace is listed"));

    check(QDir {}.mkpath(QDir { SuWorkspacePaths::baseDirectory() }.filePath(QStringLiteral("not-a-workspace"))),
          QStringLiteral("plain directory is prepared"));
    check(!SuWorkspacePaths::list().contains(QStringLiteral("not-a-workspace")),
          QStringLiteral("directory without marker is not listed"));
    QDir { SuWorkspacePaths::baseDirectory() }.rmdir(QStringLiteral("not-a-workspace"));

    SuWorkspace workspace { workspaceName };
    check(workspace.isValid(), QStringLiteral("SuWorkspace accepts the created workspace"));
    check(workspace.name() == workspaceName, QStringLiteral("workspace name round-trips"));

    const QString projectLocation = QStringLiteral("/tmp/project-location");
    check(workspace.writeProject(QStringLiteral("proj"), QStringLiteral("TestType"), projectLocation,
                                 QStringLiteral("/tmp/project-location/.gusu/GusuProject.ini"), true, &error),
          QStringLiteral("project file is written: %1").arg(error));
    check(QFileInfo { workspace.projectFilePath(QStringLiteral("proj")) }.isFile(),
          QStringLiteral("project file path exists"));

    QList<SuWorkspaceProject> projects = workspace.projects(&error);
    check(projects.size() == 1, QStringLiteral("one project is listed: %1").arg(error));
    const SuWorkspaceProject* project = findProject(projects, QStringLiteral("proj"));
    check(project && project->type == QStringLiteral("TestType") && project->location == projectLocation,
          QStringLiteral("project fields round-trip"));
    check(project && project->settingsFile.endsWith(QStringLiteral("GusuProject.ini")),
          QStringLiteral("settings file path round-trips"));
    check(project && project->opened, QStringLiteral("project starts opened"));

    check(workspace.setProjectOpened(QStringLiteral("proj"), false, &error),
          QStringLiteral("opened flag is written: %1").arg(error));
    projects = workspace.projects();
    project = findProject(projects, QStringLiteral("proj"));
    check(project && !project->opened, QStringLiteral("opened flag round-trips"));

    check(workspace.renameProject(QStringLiteral("proj"), QStringLiteral("renamed"), &error),
          QStringLiteral("project file is renamed: %1").arg(error));
    check(!QFileInfo { workspace.projectFilePath(QStringLiteral("proj")) }.exists() &&
              QFileInfo { workspace.projectFilePath(QStringLiteral("renamed")) }.isFile(),
          QStringLiteral("rename moves the project file"));

    check(workspace.removeProject(QStringLiteral("renamed"), &error),
          QStringLiteral("project file is removed: %1").arg(error));
    check(workspace.projects().isEmpty(), QStringLiteral("no project remains"));

    {
        SuWorkspaceLock first { workspacePath };
        check(first.tryLock(&error), QStringLiteral("first lock is acquired: %1").arg(error));
        check(first.isLocked(), QStringLiteral("first lock reports locked"));

        SuWorkspaceLock second { workspacePath };
        check(!second.tryLock(&error), QStringLiteral("second lock is refused"));
        check(!error.isEmpty(), QStringLiteral("refusal explains the owner: %1").arg(error));
        check(!second.isLocked(), QStringLiteral("refused lock is not locked"));

        first.unlock();
        check(!first.isLocked(), QStringLiteral("unlock releases the first lock"));

        SuWorkspaceLock third { workspacePath };
        check(third.tryLock(&error), QStringLiteral("a lock succeeds after release: %1").arg(error));
        third.unlock();
    }

    SuWorkspaceSettings::setLastWorkspace(QStringLiteral("demo"));
    SuWorkspaceSettings::setAskAtStartup(true);
    check(SuWorkspaceSettings::lastWorkspace() == QStringLiteral("demo"),
          QStringLiteral("last workspace round-trips"));
    check(SuWorkspaceSettings::askAtStartup(), QStringLiteral("ask-at-startup round-trips"));
    SuWorkspaceSettings::setLastWorkspace(QString());
    SuWorkspaceSettings::setAskAtStartup(false);
    check(SuWorkspaceSettings::lastWorkspace().isEmpty() && !SuWorkspaceSettings::askAtStartup(),
          QStringLiteral("workspace settings can be cleared"));

    QDir { workspacePath }.removeRecursively();

    if (failures == 0)
    {
        QTextStream { stdout } << "passed\n";
    }
    return failures == 0 ? 0 : 1;
}
