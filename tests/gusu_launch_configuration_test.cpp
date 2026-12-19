// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// SuLaunchConfiguration: the per-target run/debug settings in GusuProject.ini, plus the
// shell-like argument and KEY=VALUE environment text helpers the dialogs use.

#include "SuLaunchConfiguration.h"
#include "SuProject.h"
#include "SuProjectManager.h"
#include "SuWorkspacePaths.h"
#include "TestProjectCreator.h"

#include <QApplication>
#include <QSettings>
#include <QTemporaryDir>
#include <QTextStream>
#include <QcwPluginManager.h>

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
    QApplication app { argc, argv };
    QCoreApplication::setApplicationName(QStringLiteral("gusu-launch-configuration-test"));
    QCoreApplication::setOrganizationName(QStringLiteral("gusu"));
    QCoreApplication::setOrganizationDomain(QStringLiteral("gusu.dev"));

    const QString workspaceName = QStringLiteral("launch-configuration-%1").arg(QCoreApplication::applicationPid());
    QString error;
    check(SuWorkspacePaths::ensure(workspaceName, &error), QStringLiteral("workspace is created: %1").arg(error));

    TestProjectCreator creator;
    check(QcwPluginManager::instance()->registerPlugin(&creator), QStringLiteral("creator is registered"));
    check(SuProjectManager::instance()->initialize(workspaceName, &error),
          QStringLiteral("project manager initializes: %1").arg(error));

    QTemporaryDir temporary;
    const QString location = temporary.path() + QStringLiteral("/project");
    SuProject* project = creator.create(QStringLiteral("project"), location, &error);
    check(project != nullptr, QStringLiteral("project is created: %1").arg(error));
    if (!project)
    {
        return 1;
    }
    check(SuProjectManager::instance()->add(project).first, QStringLiteral("project is added"));

    // A missing target is an empty configuration.
    {
        const SuLaunchConfiguration empty = SuLaunchConfiguration::load(project, QStringLiteral("missing"));
        check(empty.arguments.isEmpty() && empty.workingDirectory.isEmpty() && empty.environment.isEmpty(),
              QStringLiteral("an unconfigured target loads as empty"));
    }

    // Save and reload the three shared fields.
    {
        SuLaunchConfiguration configuration;
        configuration.arguments = { QStringLiteral("--verbose"), QStringLiteral("two words") };
        configuration.workingDirectory = QStringLiteral("/tmp/run-here");
        configuration.environment.insert(QStringLiteral("APP_ENV"), QStringLiteral("test"));
        configuration.environment.insert(QStringLiteral("FLAGS"), QStringLiteral("a b"));
        check(configuration.save(project, QStringLiteral("app")), QStringLiteral("the configuration is saved"));

        const SuLaunchConfiguration loaded = SuLaunchConfiguration::load(project, QStringLiteral("app"));
        check(loaded.arguments == configuration.arguments &&
                  loaded.workingDirectory == QStringLiteral("/tmp/run-here") &&
                  loaded.environment.value(QStringLiteral("APP_ENV")) == QStringLiteral("test") &&
                  loaded.environment.value(QStringLiteral("FLAGS")) == QStringLiteral("a b"),
              QStringLiteral("arguments, directory and environment round-trip through the project INI"));

        const QSettings store { project->settingsFilePath(), QSettings::IniFormat };
        check(store.value(QStringLiteral("run/app/arguments")).toStringList() == configuration.arguments,
              QStringLiteral("the arguments are stored as a list under run/<target>"));
    }

    // Targets keep separate configurations; an empty target name uses the shared default.
    {
        const SuLaunchConfiguration other = SuLaunchConfiguration::load(project, QStringLiteral("other"));
        check(other.arguments.isEmpty() && other.environment.isEmpty(),
              QStringLiteral("another target does not see the first target's configuration"));

        SuLaunchConfiguration shared;
        shared.arguments = { QStringLiteral("--shared") };
        check(shared.save(project, QString {}), QStringLiteral("a target-less configuration is saved"));
        const QSettings store { project->settingsFilePath(), QSettings::IniFormat };
        check(store.value(QStringLiteral("run/default/arguments")).toStringList() ==
                  QStringList { QStringLiteral("--shared") },
              QStringLiteral("an empty target uses the run/default group"));
    }

    // Argument text: shell-like quoting round-trips for the dialogs.
    {
        const QStringList parsed =
            suSplitArguments(QStringLiteral("--mode \"two words\" \"a \\\"quote\\\"\""));
        check(parsed == QStringList { QStringLiteral("--mode"), QStringLiteral("two words"),
                                      QStringLiteral("a \"quote\"") },
              QStringLiteral("quoted argument text splits into one list entry per argument: %1")
                  .arg(parsed.join(QLatin1Char('/'))));
        check(suSplitArguments(suJoinArguments(parsed)) == parsed,
              QStringLiteral("joining and splitting the arguments round-trips"));

        const QString text = suEnvironmentText({ { QStringLiteral("A"), QStringLiteral("1") },
                                                 { QStringLiteral("B"), QStringLiteral("2 3") } });
        check(text == QStringLiteral("A=1\nB=2 3"), QStringLiteral("environment text keeps one KEY=VALUE per line"));
        QMap<QString, QString> environment;
        check(suParseEnvironmentText(text, &environment) && environment.value(QStringLiteral("B")) == QStringLiteral("2 3"),
              QStringLiteral("environment text parses back"));
        check(!suParseEnvironmentText(QStringLiteral("not an assignment"), &environment),
              QStringLiteral("a line without '=' is rejected"));
    }

    if (failures == 0)
    {
        QTextStream { stdout } << "passed\n";
    }
    return failures == 0 ? 0 : 1;
}
