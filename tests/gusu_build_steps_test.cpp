// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// Build steps: one ordered list per action (configure/build/install/clean) that mixes the build
// system's own command (the System step) with user commands, resolved per configuration from the
// project settings and run by the build service.

#include "FakeBuildSystem.h"
#include "SuBuildServiceImpl.h"
#include "SuBuildSteps.h"
#include "SuEditorService.h"
#include "SuProject.h"
#include "SuProjectManager.h"
#include "SuServices.h"
#include "SuWorkspacePaths.h"
#include "TestProjectCreator.h"

#include <QApplication>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSettings>
#include <QTemporaryDir>
#include <QTextStream>
#include <QTimer>
#include <QcwPluginManager.h>

#include <memory>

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

QStringList fileLines(const QString& path)
{
    QFile file { path };
    if (!file.open(QIODevice::ReadOnly))
    {
        return {};
    }
    return QString::fromUtf8(file.readAll()).split(QLatin1Char('\n'), Qt::SkipEmptyParts);
}

SuBuildStep commandStep(const QString& name, const QString& program, const QStringList& arguments)
{
    SuBuildStep step;
    step.kind = SuBuildStepKind::Command;
    step.name = name;
    step.program = program;
    step.arguments = arguments;
    return step;
}

SuBuildStep systemStep()
{
    SuBuildStep step;
    step.kind = SuBuildStepKind::System;
    return step;
}

/// A command step that appends @p text to @p path.
SuBuildStep appendStep(const QString& name, const QString& text, const QString& path)
{
    return commandStep(name, QStringLiteral("/bin/sh"),
                       { QStringLiteral("-c"),
                         QStringLiteral("printf '%1\\n' >> '%2'").arg(text, path) });
}

QString actionText(SuBuildAction action)
{
    switch (action)
    {
    case SuBuildAction::Configure:
        return QStringLiteral("Configure");
    case SuBuildAction::Build:
        return QStringLiteral("Build");
    case SuBuildAction::Rebuild:
        return QStringLiteral("Rebuild");
    case SuBuildAction::Clean:
        return QStringLiteral("Clean");
    case SuBuildAction::Install:
        break;
    }
    return QStringLiteral("Install");
}

QStringList expected(std::initializer_list<QString> values)
{
    QStringList list;
    for (const QString& value : values)
    {
        list.append(value);
    }
    return list;
}
} // namespace

int main(int argc, char** argv)
{
    QApplication app { argc, argv };
    QCoreApplication::setApplicationName(QStringLiteral("gusu-build-steps-test"));
    QCoreApplication::setOrganizationName(QStringLiteral("gusu"));
    QCoreApplication::setOrganizationDomain(QStringLiteral("gusu.dev"));

    const QString workspaceName = QStringLiteral("build-steps-test-%1").arg(QCoreApplication::applicationPid());
    QString error;
    check(SuWorkspacePaths::ensure(workspaceName, &error), QStringLiteral("workspace is created: %1").arg(error));

    TestProjectCreator creator;
    FakeBuildSystem buildSystem;
    check(QcwPluginManager::instance()->registerPlugin(&creator), QStringLiteral("creator is registered"));
    check(QcwPluginManager::instance()->registerPlugin(&buildSystem), QStringLiteral("build system is registered"));
    check(SuProjectManager::instance()->initialize(workspaceName, &error),
          QStringLiteral("project manager initializes: %1").arg(error));

    QTemporaryDir temporary;
    const QString location = QDir { temporary.path() }.filePath(QStringLiteral("project"));
    SuProject* project = creator.create(QStringLiteral("project"), location, &error);
    check(project != nullptr, QStringLiteral("project is created: %1").arg(error));
    if (!project)
    {
        return 1;
    }
    check(SuProjectManager::instance()->add(project).first, QStringLiteral("project is added"));

    SuServices::add<SuEditorService>(std::make_unique<SuEditorService>());
    check(SuServices::startEager(&error), QStringLiteral("the editor service starts: %1").arg(error));

    const QString marker = QDir { temporary.path() }.filePath(QStringLiteral("order.txt"));
    buildSystem.successLogPath = marker;

    SuBuildServiceImpl manager;
    check(manager.initialize(&error), QStringLiteral("manager initializes: %1").arg(error));

    int diagnostics = 0;
    QString consoleOutput;
    QObject::connect(&manager, &SuBuildService::diagnostic, [&diagnostics](const SuBuildDiagnostic&)
    {
        ++diagnostics;
    });
    QObject::connect(&manager, &SuBuildService::output, [&consoleOutput](const SuBuildOutput& chunk)
    {
        consoleOutput += chunk.text;
    });

    const auto runBuild = [&](SuBuildAction action, SuBuildResult* result) -> bool
    {
        bool finished = false;
        QEventLoop loop;
        QTimer::singleShot(15000, &loop, &QEventLoop::quit);
        const QMetaObject::Connection connection = QObject::connect(
            &manager, &SuBuildService::finished, &manager, [&](const SuBuildResult& value)
        {
            *result = value;
            finished = true;
            loop.quit();
        });
        QString startError;
        const SuBuildRequest request = manager.requestForProject(QStringLiteral("project"), action, &startError);
        const bool started = manager.build(request, &startError);
        if (!started)
        {
            result->message = startError;
            QObject::disconnect(connection);
            return false;
        }
        loop.exec();
        QObject::disconnect(connection);
        return finished;
    };

    const auto storeSteps = [&](const SuBuildSteps& steps)
    {
        return project->setSettingValue(QStringLiteral("build/configuration/debug/steps"), suBuildStepsToJson(steps));
    };

    // Every action runs its own default list: Build is configure then build, Rebuild adds clean,
    // and Clean/Install/Configure run only their list.
    {
        project->removeSettingValue(QStringLiteral("build/configuration/debug/steps"));
        const QList<QPair<SuBuildAction, QStringList>> cases {
            { SuBuildAction::Configure, expected({ QStringLiteral("configure") }) },
            { SuBuildAction::Build, expected({ QStringLiteral("configure"), QStringLiteral("build") }) },
            { SuBuildAction::Rebuild,
              expected({ QStringLiteral("clean"), QStringLiteral("configure"), QStringLiteral("build") }) },
            { SuBuildAction::Clean, expected({ QStringLiteral("clean") }) },
            { SuBuildAction::Install, expected({ QStringLiteral("install") }) },
        };
        for (const auto& testCase : cases)
        {
            QFile::remove(marker);
            SuBuildResult result;
            check(runBuild(testCase.first, &result) && result.success,
                  QStringLiteral("the default %1 list builds").arg(actionText(testCase.first)));
            check(fileLines(marker) == testCase.second,
                  QStringLiteral("the default %1 sequence is %2, got %3")
                      .arg(actionText(testCase.first), testCase.second.join(QLatin1Char(',')))
                      .arg(fileLines(marker).join(QLatin1Char(','))));
        }
    }

    // User steps keep their order around the System step of the same action.
    {
        QFile::remove(marker);
        SuBuildSteps steps = suDefaultBuildSteps();
        steps.build = { appendStep(QStringLiteral("one"), QStringLiteral("one"), marker), systemStep(),
                        appendStep(QStringLiteral("two"), QStringLiteral("two"), marker) };
        check(storeSteps(steps), QStringLiteral("the build step list is written"));

        const QList<SuBuildStep> parsed =
            manager.requestForProject(QStringLiteral("project"), SuBuildAction::Build, &error)
                .configuration.steps.build;
        check(parsed.size() == 3 && parsed.at(1).kind == SuBuildStepKind::System &&
                  parsed.first().name == QStringLiteral("one"),
              QStringLiteral("the stored build list resolves for the active configuration"));

        SuBuildResult result;
        check(runBuild(SuBuildAction::Build, &result) && result.success,
              QStringLiteral("the custom build list builds"));
        check(fileLines(marker) == expected({ QStringLiteral("configure"), QStringLiteral("one"),
                                              QStringLiteral("build"), QStringLiteral("two") }),
              QStringLiteral("build steps run around the build system command: %1")
                  .arg(fileLines(marker).join(QLatin1Char(','))));
    }

    // The configure list is configurable too, and runs before a build.
    {
        QFile::remove(marker);
        SuBuildSteps steps = suDefaultBuildSteps();
        steps.configure = { appendStep(QStringLiteral("prepare"), QStringLiteral("prepare"), marker), systemStep() };
        check(storeSteps(steps), QStringLiteral("the configure step list is written"));
        SuBuildResult result;
        check(runBuild(SuBuildAction::Build, &result) && result.success, QStringLiteral("the configure list builds"));
        check(fileLines(marker) ==
                  expected({ QStringLiteral("prepare"), QStringLiteral("configure"), QStringLiteral("build") }),
              QStringLiteral("configure steps run before the build: %1").arg(fileLines(marker).join(QLatin1Char(','))));

        QFile::remove(marker);
        check(runBuild(SuBuildAction::Configure, &result) && result.success,
              QStringLiteral("the Configure action runs the same list"));
        check(fileLines(marker) == expected({ QStringLiteral("prepare"), QStringLiteral("configure") }),
              QStringLiteral("Configure runs only the configure list"));
    }

    // Install and clean have their own lists; a custom install step does not run during Build.
    {
        QFile::remove(marker);
        SuBuildSteps steps = suDefaultBuildSteps();
        steps.install = { systemStep(), appendStep(QStringLiteral("deploy"), QStringLiteral("deploy"), marker) };
        steps.clean = { appendStep(QStringLiteral("wipe"), QStringLiteral("wipe"), marker), systemStep() };
        check(storeSteps(steps), QStringLiteral("the install and clean lists are written"));

        SuBuildResult result;
        check(runBuild(SuBuildAction::Install, &result) && result.success, QStringLiteral("install runs"));
        check(fileLines(marker) == expected({ QStringLiteral("install"), QStringLiteral("deploy") }),
              QStringLiteral("install steps run around the install command: %1")
                  .arg(fileLines(marker).join(QLatin1Char(','))));

        QFile::remove(marker);
        check(runBuild(SuBuildAction::Build, &result) && result.success, QStringLiteral("build still runs"));
        check(
            fileLines(marker) == expected({ QStringLiteral("configure"), QStringLiteral("build") }),
            QStringLiteral("install steps do not leak into a build: %1").arg(fileLines(marker).join(QLatin1Char(','))));

        QFile::remove(marker);
        check(runBuild(SuBuildAction::Clean, &result) && result.success, QStringLiteral("clean runs"));
        check(fileLines(marker) == expected({ QStringLiteral("wipe"), QStringLiteral("clean") }),
              QStringLiteral("clean steps run around the clean command"));
    }

    // A user step's output is console text, not compiler output.
    {
        QFile::remove(marker);
        diagnostics = 0;
        consoleOutput.clear();
        SuBuildSteps steps = suDefaultBuildSteps();
        steps.build = { systemStep(),
                        commandStep(QStringLiteral("noisy"), QStringLiteral("/bin/sh"),
                                    { QStringLiteral("-c"),
                                      QStringLiteral("printf 'step.cpp:2:3: error: not a diagnostic\\n'") }) };
        check(storeSteps(steps), QStringLiteral("the noisy step list is written"));
        SuBuildResult result;
        check(runBuild(SuBuildAction::Build, &result) && result.success,
              QStringLiteral("a step that prints compiler-like text succeeds"));
        check(consoleOutput.contains(QStringLiteral("step.cpp:2:3: error: not a diagnostic")),
              QStringLiteral("the step output reaches the Build console"));
        check(diagnostics == 0, QStringLiteral("step output is not parsed into Problems"));
    }

    // A failing step stops the build and names the step; later steps of the list do not run.
    {
        QFile::remove(marker);
        SuBuildSteps steps = suDefaultBuildSteps();
        steps.build = { systemStep(),
                        commandStep(QStringLiteral("failing"), QStringLiteral("/bin/sh"),
                                    { QStringLiteral("-c"), QStringLiteral("exit 3") }),
                        appendStep(QStringLiteral("after"), QStringLiteral("after"), marker) };
        check(storeSteps(steps), QStringLiteral("the failing step list is written"));
        SuBuildResult result;
        check(runBuild(SuBuildAction::Build, &result), QStringLiteral("the failing build finishes"));
        check(!result.success && result.exitCode == 3, QStringLiteral("the step exit code fails the build"));
        check(result.message.contains(QStringLiteral("failing")),
              QStringLiteral("the failure names the step: %1").arg(result.message));
        check(!fileLines(marker).contains(QStringLiteral("after")),
              QStringLiteral("steps after a failure do not run"));
        check(fileLines(marker) == expected({ QStringLiteral("configure"), QStringLiteral("build") }),
              QStringLiteral("the System step before the failure did run"));
    }

    // A disabled step is skipped.
    {
        QFile::remove(marker);
        SuBuildStep disabled = appendStep(QStringLiteral("skipped"), QStringLiteral("skipped"), marker);
        disabled.enabled = false;
        SuBuildSteps steps = suDefaultBuildSteps();
        steps.build = { systemStep(), disabled };
        check(storeSteps(steps), QStringLiteral("the disabled step list is written"));
        SuBuildResult result;
        check(runBuild(SuBuildAction::Build, &result) && result.success,
              QStringLiteral("a disabled step does not fail the build"));
        check(fileLines(marker) == expected({ QStringLiteral("configure"), QStringLiteral("build") }),
              QStringLiteral("a disabled step does not run"));
    }

    // The first gusu format was one bare array for the build list: it still loads as `build`.
    {
        QFile::remove(marker);
        QJsonArray legacyArray;
        legacyArray.append(QJsonObject { { QStringLiteral("kind"), QStringLiteral("system") } });
        legacyArray.append(QJsonObject {
            { QStringLiteral("kind"), QStringLiteral("command") },
            { QStringLiteral("name"), QStringLiteral("legacy") },
            { QStringLiteral("program"), QStringLiteral("/bin/sh") },
            { QStringLiteral("arguments"),
              QJsonArray { QStringLiteral("-c"), QStringLiteral("printf 'legacy\\n' >> '%1'").arg(marker) } },
        });
        const QString legacyJson = QString::fromUtf8(QJsonDocument { legacyArray }.toJson(QJsonDocument::Compact));
        check(project->setSettingValue(QStringLiteral("build/configuration/debug/steps"), legacyJson),
              QStringLiteral("the legacy array is written"));
        const SuBuildSteps parsed = suBuildStepsFromJson(legacyJson);
        check(parsed.build.size() == 2 && parsed.configure.size() == 1 && parsed.install.size() == 1 &&
                  parsed.clean.size() == 1,
              QStringLiteral("a legacy array fills the build list and defaults the others"));
        SuBuildResult result;
        check(runBuild(SuBuildAction::Build, &result) && result.success, QStringLiteral("the migrated list builds"));
        check(fileLines(marker) ==
                  expected({ QStringLiteral("configure"), QStringLiteral("build"), QStringLiteral("legacy") }),
              QStringLiteral("the legacy step runs after the System step"));
    }

    // Invalid JSON falls back to the default lists.
    {
        const SuBuildSteps fallback = suBuildStepsFromJson(QStringLiteral("{oops"));
        check(fallback.build.size() == 1 && fallback.configure.size() == 1 && fallback.install.size() == 1 &&
                  fallback.clean.size() == 1,
              QStringLiteral("invalid JSON falls back to one System step per list"));
        project->removeSettingValue(QStringLiteral("build/configuration/debug/steps"));
    }

    // A command step without a program is a preflight failure that names the action and step.
    {
        SuBuildSteps steps = suDefaultBuildSteps();
        steps.install = { systemStep(), commandStep(QStringLiteral("empty"), {}, {}) };
        check(storeSteps(steps), QStringLiteral("the empty step list is written"));
        SuBuildResult result;
        error.clear();
        check(!runBuild(SuBuildAction::Install, &result), QStringLiteral("a step without a command is rejected"));
        check(result.message.contains(QStringLiteral("empty")) && result.message.contains(QStringLiteral("Install")),
              QStringLiteral("the empty step is named: %1").arg(result.message));
        project->removeSettingValue(QStringLiteral("build/configuration/debug/steps"));
    }

    SuServices::shutdown();
    if (failures == 0)
    {
        QTextStream { stdout } << "passed\n";
    }
    return failures == 0 ? 0 : 1;
}
