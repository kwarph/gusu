// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// Python debug launch: an artifact's direct debugpy adapter bypasses the debugger store, carries
// the interpreter as the DAP `python` field and disables the native stop-at-main breakpoint.

#include "TestPluginPaths.h"
#include "SuDebugService.h"
#include "SuDebugTypes.h"
#include "SuServices.h"
#include "TestTools.h"

#include <QApplication>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QSettings>
#include <QStandardPaths>
#include <QStringList>
#include <QTemporaryDir>
#include <QTextStream>
#include <QThread>

#include <QcwPluginLoader.h>
#include <QcwSettings.h>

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

bool waitFor(const std::function<bool()>& predicate, int timeoutMs = 5000)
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
} // namespace

int main(int argc, char** argv)
{
    QApplication app { argc, argv };
    QCoreApplication::setApplicationName(QStringLiteral("gusu-python-debug-test"));
    QCoreApplication::setOrganizationName(QStringLiteral("gusu"));

    const QString python = gusuTestPythonExecutable();
    const QString adapterScript = QStringLiteral(GUSU_SOURCE_DIR) + QStringLiteral("/tests/fake_dap_adapter.py");
    if (python.isEmpty() || !QFileInfo::exists(adapterScript))
    {
        QTextStream { stdout } << "skip: python3 or the fake adapter is unavailable\n";
        return 77;
    }

    check(loadGusuTestPlugin(QStringLiteral(GUSU_PLUGIN_DIR) + QStringLiteral("/gsdebugservice")),
          QStringLiteral("the debug plugin loads"));
    {
        QSettings settings = QcwSettings::get();
        // The direct adapter on the request must win over this broken global override.
        settings.setValue(QStringLiteral("gusu/debug/adapter"), QStringLiteral("/nonexistent-debugger"));
        settings.sync();
    }
    QString error;
    check(SuServices::startEager(&error), QStringLiteral("the debug service starts: %1").arg(error));
    auto* service = SuServices::get<SuDebugService>();
    check(service != nullptr, QStringLiteral("the debug service is reachable"));
    if (!service)
    {
        SuServices::shutdown();
        return 1;
    }

    QTemporaryDir directory;
    const QString script = directory.path() + QStringLiteral("/main.py");
    QFile file { script };
    check(file.open(QIODevice::WriteOnly | QIODevice::Truncate) && file.write("print('hi')\n") > 0,
          QStringLiteral("the Python script fixture is written"));
    file.close();

    bool started = false;
    bool ended = false;
    QStringList output;
    QStringList errors;
    QObject::connect(service, &SuDebugService::sessionStarted, &app, [&started]()
    {
        started = true;
    });
    QObject::connect(service, &SuDebugService::sessionEnded, &app, [&ended]()
    {
        ended = true;
    });
    QObject::connect(service, &SuDebugService::output, &app, [&output](const QString&, const QString& text)
    {
        output.append(text);
    });
    QObject::connect(service, &SuDebugService::errorOccurred, &app, [&errors](const QString& message)
    {
        errors.append(message);
    });

    SuDebugLaunchRequest request;
    request.mode = SuDebugLaunchRequest::Mode::Launch;
    request.program = script;
    request.interpreter = python;
    request.workingDirectory = directory.path();
    request.stopAtMain = false;
    request.adapterProgram = python;
    request.adapterArguments = { adapterScript, QStringLiteral("--log-launch") };
    check(service->startSession(nullptr, request), QStringLiteral("the service accepts the interpreted launch"));
    check(waitFor(
              [&]()
    {
        return started;
    }),
          QStringLiteral("the debug session starts through the direct adapter"));

    const QString joined = output.join(QString());
    check(joined.contains(QStringLiteral("launch program=%1").arg(script)) &&
              joined.contains(QStringLiteral("python=%1").arg(python)),
          QStringLiteral("the DAP launch carries the script and the python interpreter: %1").arg(joined));
    check(!joined.contains(QStringLiteral("function breakpoints")),
          QStringLiteral("Python does not get the native stop-at-main function breakpoint"));
    check(errors.isEmpty(),
          QStringLiteral("the debug session reports no error: %1").arg(errors.join(QStringLiteral(" | "))));

    service->stopSession();
    check(waitFor(
              [&ended]()
    {
        return ended;
    }),
          QStringLiteral("the debug session ends"));

    // Module launches use DAP's module field instead of program; the interpreter still travels
    // in the python field and the same direct debugpy adapter is selected.
    started = false;
    error.clear();
    output.clear();
    errors.clear();
    SuDebugLaunchRequest moduleRequest;
    moduleRequest.mode = SuDebugLaunchRequest::Mode::Launch;
    moduleRequest.moduleName = QStringLiteral("pkg.mod");
    moduleRequest.interpreter = python;
    moduleRequest.workingDirectory = directory.path();
    moduleRequest.stopAtMain = false;
    moduleRequest.adapterProgram = python;
    moduleRequest.adapterArguments = { adapterScript, QStringLiteral("--log-launch") };
    check(service->startSession(nullptr, moduleRequest),
          QStringLiteral("the service accepts an interpreted module launch"));
    check(waitFor(
              [&started]()
    {
        return started;
    }),
          QStringLiteral("the module debug session starts"));
    const QString moduleJoined = output.join(QString());
    check(moduleJoined.contains(QStringLiteral("launch program= module=pkg.mod python=%1").arg(python)),
          QStringLiteral("the DAP launch carries the module and the python interpreter: %1").arg(moduleJoined));
    check(errors.isEmpty(),
          QStringLiteral("the module debug session reports no error: %1").arg(errors.join(QStringLiteral(" | "))));

    service->stopSession();
    SuServices::shutdown();
    return failures == 0 ? 0 : 1;
}
