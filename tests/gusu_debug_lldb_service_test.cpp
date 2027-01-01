// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// Optional end-to-end check of gsdebug + the real lldb-dap adapter, through the Debugger page
// selection path (no gusu/debug/adapter key). Skips when lldb-dap is unavailable.

#include "TestPluginPaths.h"
#include "TestTools.h"
#include "SuDebugService.h"
#include "SuDebugSession.h"
#include "SuDebuggerEntry.h"
#include "SuDebuggerStore.h"
#include "SuServices.h"

#include <QApplication>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFileInfo>
#include <QSettings>
#include <QStandardPaths>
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

bool waitFor(const std::function<bool()>& predicate, int timeoutMs)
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
        QThread::msleep(10);
    }
    return true;
}
} // namespace

int main(int argc, char** argv)
{
    QApplication app { argc, argv };
    QCoreApplication::setApplicationName(QStringLiteral("gusu-debug-lldb-service-test"));
    QCoreApplication::setOrganizationName(QStringLiteral("gusu"));

    const QString lldb = QStandardPaths::findExecutable(QStringLiteral("lldb"));
    const QString lldbDap = QStandardPaths::findExecutable(QStringLiteral("lldb-dap"));
    if (lldb.isEmpty() || lldbDap.isEmpty())
    {
        QTextStream { stdout } << "skip: lldb/lldb-dap are not available\n";
        return 77;
    }

    const QString pluginDirectory = QStringLiteral(GUSU_PLUGIN_DIR);
    check(loadGusuTestPlugin(pluginDirectory + QStringLiteral("/gsdebugservice")),
          QStringLiteral("the debug plugin loads"));

    QSettings settings = QcwSettings::get();
    settings.remove(QStringLiteral("gusu/debug/adapter"));
    settings.remove(QStringLiteral("gusu/debug/adapterArguments"));
    settings.sync();

    SuDebuggerEntry debugger;
    debugger.id = QStringLiteral("manual/lldb-dap-test");
    debugger.name = QStringLiteral("LLDB DAP test");
    debugger.path = lldb;
    debugger.type = QStringLiteral("LLDB");
    debugger.adapterProgram = lldbDap;
    // --no-lldbinit: the test must not depend on the developer's ~/.lldbinit. A debuginfod
    // setting there can make LLDB query a symbol server while it launches the debuggee.
    debugger.adapterArguments = { QStringLiteral("--no-lldbinit") };
    debugger.dapSupported = true;
    debugger.source = QStringLiteral("manual");
    SuDebuggerStore::setEntries(QStringLiteral("cpp"), { debugger });
    SuDebuggerStore::setDefaultId(QStringLiteral("cpp"), debugger.id);

    QString error;
    check(SuServices::startEager(&error), QStringLiteral("the debug service starts: %1").arg(error));
    auto* service = SuServices::get<SuDebugService>();
    check(service != nullptr, QStringLiteral("the debug service is reachable"));
    if (!service)
    {
        SuServices::shutdown();
        return 1;
    }

    bool started = false;
    bool ended = false;
    bool stopped = false;
    bool continued = false;
    QStringList errors;
    QStringList output;
    QObject::connect(service, &SuDebugService::sessionStarted, &app, [&started]()
    {
        started = true;
    });
    QObject::connect(service, &SuDebugService::sessionEnded, &app, [&ended]()
    {
        ended = true;
    });
    QObject::connect(service, &SuDebugService::stopped, &app, [&stopped](const QString&)
    {
        stopped = true;
    });
    QObject::connect(service, &SuDebugService::continued, &app, [&continued]()
    {
        continued = true;
    });
    QObject::connect(service, &SuDebugService::errorOccurred, &app, [&errors](const QString& message)
    {
        errors.append(message);
    });
    QObject::connect(service, &SuDebugService::output, &app, [&output](const QString&, const QString& text)
    {
        output.append(text);
    });

    SuDebugLaunchRequest request;
    request.mode = SuDebugLaunchRequest::Mode::Launch;
    request.program = gusuTestToolPath();
    request.workingDirectory = QDir::tempPath();
    request.stopOnEntry = true;
    request.adapterScope = QStringLiteral("cpp");
    request.debuggerId = debugger.id;
    check(service->startSession(nullptr, request), QStringLiteral("the service accepts an lldb-dap launch"));
    const bool sessionStarted = waitFor([&started]()
    {
        return started;
    }, 15000);
    check(sessionStarted,
          QStringLiteral("the lldb-dap session starts (errors: %1)").arg(errors.join(QStringLiteral(" | "))));
    if (!sessionStarted)
    {
        QTextStream { stderr } << "lldb-dap output: " << output.join(QString()).right(2000) << '\n';
    }
    check(errors.isEmpty(), QStringLiteral("no lldb-dap session error: %1").arg(errors.join(QStringLiteral(" | "))));
    check(waitFor(
              [&stopped]()
    {
        return stopped;
    },
          10000),
          QStringLiteral("the lldb-dap session stops at main"));
    auto* session = service->session();
    check(session != nullptr && session->currentThreadId() > 0,
          QStringLiteral("the session has a current thread for run control"));
    if (session)
    {
        session->stepOver();
        check(waitFor(
                  [&continued]()
        {
            return continued;
        },
              5000),
              QStringLiteral("Step Over reaches the lldb-dap adapter"));
        check(waitFor(
                  [&stopped, &ended]()
        {
            return stopped || ended;
        },
              5000),
              QStringLiteral("the stepped session settles on a stop or exit"));
    }

    service->stopSession();
    check(waitFor(
              [&ended]()
    {
        return ended;
    },
          5000),
          QStringLiteral("the lldb-dap session stops"));

    settings.remove(QStringLiteral("gusu/debug/cpp"));
    settings.sync();
    SuServices::shutdown();
    return failures == 0 ? 0 : 1;
}
