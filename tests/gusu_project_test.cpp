// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// Project creation and settings through SuProjectCreator, without a plugin loader.

#include "SuProject.h"
#include "SuProjectCreator.h"
#include "SuProjectManager.h"
#include "SuWorkspacePaths.h"
#include "TestProjectCreator.h"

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

} // namespace

int main(int argc, char** argv)
{
    QCoreApplication app { argc, argv };
    QCoreApplication::setApplicationName(QStringLiteral("gusu-project-test"));
    QCoreApplication::setOrganizationName(QStringLiteral("gusu"));
    QCoreApplication::setOrganizationDomain(QStringLiteral("gusu.dev"));

    QTemporaryDir temporary;
    check(temporary.isValid(), QStringLiteral("temporary directory is available"));

    const QString workspaceName = QStringLiteral("project-test-%1").arg(QCoreApplication::applicationPid());
    QString error;
    check(SuWorkspacePaths::ensure(workspaceName, &error), QStringLiteral("workspace is created: %1").arg(error));
    check(SuProjectManager::instance()->initialize(workspaceName, &error),
          QStringLiteral("project manager opens the workspace: %1").arg(error));

    TestProjectCreator creator;
    const QString name = QStringLiteral("project");
    const QString location = QDir { temporary.path() }.filePath(name);
    SuProject* project = creator.create(name, location, &error);
    check(project != nullptr, QStringLiteral("project is created: %1").arg(error));
    if (!project)
    {
        return 1;
    }

    check(project->name() == name, QStringLiteral("project name is set"));
    check(project->location() == QDir { location }.absolutePath(), QStringLiteral("location is absolute"));
    check(project->type() == QStringLiteral("gusu.TestProject"), QStringLiteral("type comes from the creator"));
    check(QFileInfo { location }.isDir(), QStringLiteral("postCreate created the project directory"));
    check(QFileInfo { project->settingsFilePath() }.isFile(), QStringLiteral("settings file exists"));
    check(project->settingsFilePath().startsWith(QDir { location }.absolutePath() + QStringLiteral("/.gusu/")),
          QStringLiteral("writable project uses local .gusu settings"));

    check(!project->hasSettingValue(QStringLiteral("build/buildType")),
          QStringLiteral("no override exists initially"));
    check(project->settingValue(QStringLiteral("build/buildType"), QStringLiteral("Debug")).toString() ==
              QStringLiteral("Debug"),
          QStringLiteral("fallback value is returned without an override"));
    check(project->setSettingValue(QStringLiteral("build/buildType"), QStringLiteral("Release")),
          QStringLiteral("override is written"));
    check(project->hasSettingValue(QStringLiteral("build/buildType")), QStringLiteral("override is visible"));
    check(project->settingValue(QStringLiteral("build/buildType")).toString() == QStringLiteral("Release"),
          QStringLiteral("override is read back"));
    check(project->removeSettingValue(QStringLiteral("build/buildType")), QStringLiteral("override is removed"));
    check(!project->hasSettingValue(QStringLiteral("build/buildType")), QStringLiteral("override is gone"));

    SuProjectContext context;
    context.name = name;
    context.location = project->location();
    context.settingsFile = project->settingsFilePath();
    SuProject* loaded = creator.load(context, &error);
    check(loaded != nullptr, QStringLiteral("existing project loads: %1").arg(error));
    if (loaded)
    {
        check(loaded->name() == name && loaded->type() == project->type(),
              QStringLiteral("loaded project keeps name and type"));
        check(loaded->settingsFilePath() == project->settingsFilePath(),
              QStringLiteral("loaded project keeps the settings file"));
        delete loaded;
    }

    delete project;
    QDir { temporary.path() }.removeRecursively();
    QDir { SuWorkspacePaths::pathFor(workspaceName) }.removeRecursively();

    if (failures == 0)
    {
        QTextStream { stdout } << "passed\n";
    }
    return failures == 0 ? 0 : 1;
}
