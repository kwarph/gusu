// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// Python run configurations: project storage, interpreter resolution, script/module process
// requests, editor save-before-run and module DAP requests.

#include "TestPluginPaths.h"
#include "SuInterpreterStore.h"
#include "SuProject.h"
#include "SuProjectManager.h"
#include "SuPythonExecution.h"
#include "SuPythonRunConfiguration.h"
#include "SuPythonRunConfigurationDialog.h"
#include "SuRunService.h"
#include "SuServices.h"
#include "SuTextEditor.h"
#include "SuWorkspacePaths.h"
#include "TestProjectCreator.h"
#include "TestTools.h"

#include <QApplication>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QLineEdit>
#include <QPushButton>
#include <QTemporaryDir>
#include <QTextCursor>
#include <QTextStream>
#include <QThread>

#include <QcwPluginLoader.h>
#include <QcwPluginManager.h>

#include <functional>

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

bool writeFile(const QString& path, const QByteArray& content)
{
    QDir {}.mkpath(QFileInfo { path }.absolutePath());
    QFile file { path };
    return file.open(QIODevice::WriteOnly | QIODevice::Truncate) && file.write(content) == content.size();
}

bool waitFor(const std::function<bool()>& predicate, int timeoutMs = 10000)
{
    QElapsedTimer timer;
    timer.start();
    while (!predicate())
    {
        if (timer.elapsed() > timeoutMs)
        {
            return false;
        }
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
        QThread::msleep(5);
    }
    return true;
}

struct RunProbe
{
    QString runId;
    QString output;
    QString error;
    bool finished { false };
    bool crashed { false };
    int exitCode { -1 };
};

RunProbe probeRun(const std::function<QString()>& starter)
{
    RunProbe probe;
    auto* service = SuServices::get<SuRunService>();
    if (!service)
    {
        probe.error = QStringLiteral("the run service is unavailable");
        return probe;
    }

    const QMetaObject::Connection outputConnection =
        QObject::connect(service, &SuRunService::output, service, [&probe](const SuRunOutput& output)
    {
        if (!probe.runId.isEmpty() && output.runId == probe.runId)
        {
            probe.output.append(output.text);
        }
    });
    const QMetaObject::Connection finishedConnection =
        QObject::connect(service, &SuRunService::finished, service, [&probe](const SuRunResult& result)
    {
        if (!probe.runId.isEmpty() && result.runId == probe.runId)
        {
            probe.finished = true;
            probe.crashed = result.crashed;
            probe.exitCode = result.exitCode;
        }
    });

    probe.runId = starter();
    if (!probe.runId.isEmpty() && !waitFor([&probe]()
    {
        return probe.finished;
    }))
    {
        probe.error = QStringLiteral("the run did not finish");
        service->terminate(probe.runId);
    }
    QObject::disconnect(outputConnection);
    QObject::disconnect(finishedConnection);
    return probe;
}
} // namespace

int main(int argc, char** argv)
{
    QApplication app { argc, argv };
    QCoreApplication::setApplicationName(QStringLiteral("gusu-python-run-config-test"));
    QCoreApplication::setOrganizationName(QStringLiteral("gusu"));
    QCoreApplication::setOrganizationDomain(QStringLiteral("gusu.dev"));

    const QString python = gusuTestPythonExecutable();
    if (python.isEmpty())
    {
        QTextStream { stdout } << "skip: python3 is unavailable\n";
        return 77;
    }

    check(loadGusuTestPlugin(QStringLiteral("gsrunservice")), QStringLiteral("the run service plugin loads"));
    QString error;
    check(SuServices::startEager(&error), QStringLiteral("the run service starts: %1").arg(error));
    auto* runService = SuServices::get<SuRunService>();
    check(runService != nullptr, QStringLiteral("the run service is reachable"));
    if (!runService)
    {
        SuServices::shutdown();
        return 1;
    }

    const QString workspaceName = QStringLiteral("python-run-config-test-%1").arg(QCoreApplication::applicationPid());
    check(SuWorkspacePaths::ensure(workspaceName, &error), QStringLiteral("the workspace is created: %1").arg(error));
    check(SuProjectManager::instance()->initialize(workspaceName, &error),
          QStringLiteral("the project manager initializes: %1").arg(error));

    QTemporaryDir temporary;
    TestProjectCreator creator;
    check(QcwPluginManager::instance()->registerPlugin(&creator),
          QStringLiteral("the test project creator is registered"));
    SuProject* project = creator.create(QStringLiteral("pyproj"), temporary.path() + QStringLiteral("/pyproj"), &error);
    check(project != nullptr, QStringLiteral("the project is created: %1").arg(error));
    if (!project)
    {
        SuServices::shutdown();
        return 1;
    }
    check(SuProjectManager::instance()->add(project).first, QStringLiteral("the project is added"));
    SuProjectManager::instance()->open(QStringLiteral("pyproj"));

    SuInterpreterEntry interpreter;
    interpreter.id = QStringLiteral("test/python");
    interpreter.name = QStringLiteral("Test Python");
    interpreter.kind = QStringLiteral("System");
    interpreter.executable = python;
    interpreter.environmentPath = QFileInfo { python }.absolutePath();
    interpreter.source = QStringLiteral("manual");
    SuInterpreterStore::setEntries(QStringLiteral("python"), { interpreter });
    check(project->setSettingValue(QStringLiteral("build/python/defaultToolchain"), interpreter.id),
          QStringLiteral("the project selects its interpreter"));

    const QString script = project->location() + QStringLiteral("/main.py");
    check(writeFile(script, "import os, sys\n"
                            "print('PYRUN', sys.argv[1], os.environ.get('GUSU_TEST_ENV', ''), "
                            "os.getcwd().replace(os.sep, '/'))\n"),
          QStringLiteral("the script fixture is written"));

    // Model and project storage.
    SuPythonRunConfiguration configuration;
    configuration.name = QStringLiteral("Run main");
    configuration.kind = SuPythonRunTargetKind::Script;
    configuration.scriptPath = script;
    configuration.arguments = { QStringLiteral("arg-value") };
    configuration.workingDirectory = project->location();
    configuration.environment.insert(QStringLiteral("GUSU_TEST_ENV"), QStringLiteral("hello"));
    check(configuration.isValid(), QStringLiteral("the script configuration is valid"));
    check(SuPythonRunConfigurationStore::put(project, &configuration),
          QStringLiteral("the run configuration is saved"));
    check(!configuration.id.isEmpty(), QStringLiteral("a saved configuration gets an id"));
    const QList<SuPythonRunConfiguration> stored = SuPythonRunConfigurationStore::configurations(project);
    check(stored.size() == 1 && stored.first().id == configuration.id &&
              stored.first().arguments == configuration.arguments &&
              stored.first().environment.value(QStringLiteral("GUSU_TEST_ENV")) == QStringLiteral("hello"),
          QStringLiteral("the configuration round-trips through the project INI"));

    // Script process request.
    SuRunRequest scriptRequest = SuPythonExecution::runRequest(project, configuration, &error);
    check(error.isEmpty() && scriptRequest.executablePath == python,
          QStringLiteral("the script request uses the project's selected interpreter"));
    check(scriptRequest.arguments == QStringList { script, QStringLiteral("arg-value") },
          QStringLiteral("the script request passes the script and its arguments"));
    check(scriptRequest.workingDirectory == project->location() &&
              scriptRequest.environment.value(QStringLiteral("GUSU_TEST_ENV")) == QStringLiteral("hello"),
          QStringLiteral("the script request carries the working directory and environment"));

    // Module process request and module debug request.
    SuPythonRunConfiguration moduleConfiguration;
    moduleConfiguration.name = QStringLiteral("Run module");
    moduleConfiguration.kind = SuPythonRunTargetKind::Module;
    moduleConfiguration.moduleName = QStringLiteral("pkg");
    SuRunRequest moduleRequest = SuPythonExecution::runRequest(project, moduleConfiguration, &error);
    check(error.isEmpty() && moduleRequest.executablePath == python &&
              moduleRequest.arguments == QStringList { QStringLiteral("-m"), QStringLiteral("pkg") },
          QStringLiteral("a module request passes -m and the module name"));

    const SuDebugLaunchRequest moduleDebug = SuPythonExecution::debugRequest(project, moduleConfiguration, &error);
    check(error.isEmpty() && moduleDebug.program.isEmpty() && moduleDebug.moduleName == QStringLiteral("pkg"),
          QStringLiteral("module debugging sends the DAP module target instead of a program"));
    check(moduleDebug.interpreter == python && moduleDebug.adapterProgram == python &&
              moduleDebug.adapterArguments == QStringList { QStringLiteral("-m"), QStringLiteral("debugpy.adapter") },
          QStringLiteral("module debugging uses debugpy through the selected interpreter"));
    check(!moduleDebug.stopAtMain, QStringLiteral("Python debugging does not use the native stopAtMain breakpoint"));

    const SuDebugLaunchRequest scriptDebug = SuPythonExecution::debugRequest(project, configuration, &error);
    check(error.isEmpty() && scriptDebug.program == script && scriptDebug.moduleName.isEmpty() &&
              scriptDebug.arguments == QStringList { QStringLiteral("arg-value") },
          QStringLiteral("script debugging keeps the script path and arguments"));

    // The run-configuration dialog edits both target kinds and returns the typed values.
    {
        SuPythonRunConfigurationDialog dialog { project, SuPythonRunConfiguration {} };
        auto* name = dialog.findChild<QLineEdit*>(QStringLiteral("pythonRunConfigurationName"));
        auto* scriptPath = dialog.findChild<QLineEdit*>(QStringLiteral("pythonRunConfigurationScriptPath"));
        auto* arguments = dialog.findChild<QLineEdit*>(QStringLiteral("pythonRunConfigurationArguments"));
        auto* buttons = dialog.findChild<QDialogButtonBox*>();
        check(name && scriptPath && arguments && buttons,
              QStringLiteral("the run-configuration dialog exposes its script fields"));
        if (name && scriptPath && arguments && buttons)
        {
            name->setText(QStringLiteral("Dialog script"));
            scriptPath->setText(script);
            arguments->setText(QStringLiteral("one \"two words\""));
            buttons->button(QDialogButtonBox::Ok)->click();
            check(dialog.result() == QDialog::Accepted,
                  QStringLiteral("the script configuration dialog accepts valid input"));
            const SuPythonRunConfiguration accepted = dialog.configuration();
            check(accepted.name == QStringLiteral("Dialog script") && accepted.kind == SuPythonRunTargetKind::Script &&
                      accepted.scriptPath == QFileInfo { script }.absoluteFilePath() &&
                      accepted.arguments == QStringList { QStringLiteral("one"), QStringLiteral("two words") },
                  QStringLiteral("the dialog returns the script configuration values"));
        }
    }
    {
        SuPythonRunConfiguration source = moduleConfiguration;
        SuPythonRunConfigurationDialog dialog { project, source };
        auto* kind = dialog.findChild<QComboBox*>(QStringLiteral("pythonRunConfigurationKind"));
        auto* module = dialog.findChild<QLineEdit*>(QStringLiteral("pythonRunConfigurationModuleName"));
        auto* name = dialog.findChild<QLineEdit*>(QStringLiteral("pythonRunConfigurationName"));
        auto* buttons = dialog.findChild<QDialogButtonBox*>();
        check(kind && module && name && buttons,
              QStringLiteral("the run-configuration dialog exposes its module fields"));
        if (kind && module && name && buttons)
        {
            kind->setCurrentIndex(1);
            name->setText(QStringLiteral("Dialog module"));
            module->setText(QStringLiteral("pkg.tool"));
            buttons->button(QDialogButtonBox::Ok)->click();
            check(dialog.result() == QDialog::Accepted &&
                      dialog.configuration().kind == SuPythonRunTargetKind::Module &&
                      dialog.configuration().moduleName == QStringLiteral("pkg.tool") &&
                      dialog.configuration().scriptPath.isEmpty(),
                  QStringLiteral("the dialog switches to a module target"));
        }
    }

    // Real script run.
    const RunProbe scriptRun = probeRun([&]()
    {
        return SuPythonExecution::startRun(nullptr, project, configuration, &error);
    });
    check(!scriptRun.runId.isEmpty() && scriptRun.error.isEmpty(),
          QStringLiteral("the script run starts: %1").arg(scriptRun.error));
    check(scriptRun.finished && !scriptRun.crashed && scriptRun.exitCode == 0,
          QStringLiteral("the script run exits successfully"));
    check(
        scriptRun.output.contains(QStringLiteral("PYRUN arg-value hello %1").arg(QDir::cleanPath(project->location()))),
        QStringLiteral("the script sees its arguments, environment and working directory: %1").arg(scriptRun.output));

    // Real module run.
    check(writeFile(project->location() + QStringLiteral("/pkg/__init__.py"), {}),
          QStringLiteral("the package fixture is written"));
    check(writeFile(project->location() + QStringLiteral("/pkg/__main__.py"), "print('PYMODULE', __package__)\n"),
          QStringLiteral("the module entry point is written"));
    const RunProbe moduleRun = probeRun([&]()
    {
        return SuPythonExecution::startRun(nullptr, project, moduleConfiguration, &error);
    });
    check(moduleRun.finished && moduleRun.exitCode == 0 && moduleRun.output.contains(QStringLiteral("PYMODULE pkg")),
          QStringLiteral("python -m starts the module: %1").arg(moduleRun.output));

    // Editor save-before-run: a modified buffer reaches the run output.
    const QString editorFile = project->location() + QStringLiteral("/edited.py");
    check(writeFile(editorFile, "print('EDITOR saved')\n"), QStringLiteral("the editor fixture is written"));
    SuTextEditor editor;
    editor.openPath(editorFile);
    {
        QTextCursor cursor { editor.document() };
        cursor.movePosition(QTextCursor::End);
        cursor.insertText(QStringLiteral("print('EDITOR changed')\n"));
    }
    check(editor.isModified(), QStringLiteral("the editor buffer is modified"));

    QString editorOutput;
    bool editorStarted = false;
    bool editorFinished = false;
    int editorExitCode = -1;
    const QMetaObject::Connection outputConnection =
        QObject::connect(runService, &SuRunService::started, &app, [&editorStarted](const SuRunInfo&)
    {
        editorStarted = true;
    });
    const QMetaObject::Connection editorOutputConnection =
        QObject::connect(runService, &SuRunService::output, &app, [&editorOutput](const SuRunOutput& output)
    {
        editorOutput.append(output.text);
    });
    const QMetaObject::Connection editorFinishedConnection = QObject::connect(
        runService, &SuRunService::finished, &app, [&editorFinished, &editorExitCode](const SuRunResult& result)
    {
        editorFinished = true;
        editorExitCode = result.exitCode;
    });
    check(SuPythonExecution::runEditorFile(nullptr, &editor, false, &error),
          QStringLiteral("the editor's current file starts: %1").arg(error));
    check(waitFor(
              [&editorFinished]()
    {
        return editorFinished;
    }),
          QStringLiteral("the editor file run finishes"));
    QObject::disconnect(outputConnection);
    QObject::disconnect(editorOutputConnection);
    QObject::disconnect(editorFinishedConnection);
    check(editorStarted && editorExitCode == 0 && editorOutput.contains(QStringLiteral("EDITOR saved")) &&
              editorOutput.contains(QStringLiteral("EDITOR changed")),
          QStringLiteral("the modified buffer is saved before running: %1").arg(editorOutput));
    check(!editor.isModified(), QStringLiteral("saving before the run clears the modified flag"));

    SuServices::shutdown();
    return failures == 0 ? 0 : 1;
}
