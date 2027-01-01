// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// Optional end-to-end check of gsdebug + the real gdb -i=dap adapter. This is the same path the
// Debug view uses: deferConfiguration, an (empty) breakpoint round, configurationDone, stop.
// Skips when GDB is missing or older than 14.

#include "TestPluginPaths.h"
#include "TestTools.h"
#include "SuBreakpointManager.h"
#include "SuDebugService.h"
#include "SuDebugSession.h"
#include "SuServices.h"

#include <QApplication>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QProcess>
#include <QTemporaryDir>
#include <QFile>
#include <QRegularExpression>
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
    QCoreApplication::setApplicationName(QStringLiteral("gusu-debug-gdb-service-test"));
    QCoreApplication::setOrganizationName(QStringLiteral("gusu"));
    const QString debuggee = gusuTestToolPath();

    const QString gdb = QStandardPaths::findExecutable(QStringLiteral("gdb"));
    if (gdb.isEmpty())
    {
        QTextStream { stdout } << "skip: gdb is not available\n";
        return 77;
    }
    QProcess version;
    version.start(gdb, { QStringLiteral("--version") });
    if (!version.waitForFinished(3000))
    {
        QTextStream { stdout } << "skip: gdb --version did not answer\n";
        return 77;
    }
    const QRegularExpressionMatch match =
        QRegularExpression(QStringLiteral("(\\d+)\\.\\d+")).match(QString::fromUtf8(version.readAllStandardOutput()));
    if (!match.hasMatch() || match.captured(1).toInt() < 14)
    {
        QTextStream { stdout } << "skip: gdb 14 or newer is required for -i=dap\n";
        return 77;
    }
    // GDB 15's DAP launch has no stopOnEntry option (it was added in GDB 16); the launch simply
    // ignores that field. Stop at entry is exercised on adapters that implement it.
    const bool supportsStopOnEntry = match.captured(1).toInt() >= 16;

    const QString pluginDirectory = QStringLiteral(GUSU_PLUGIN_DIR);
    check(loadGusuTestPlugin(pluginDirectory + QStringLiteral("/gsdebugservice")),
          QStringLiteral("the debug plugin loads"));

    QSettings settings = QcwSettings::get();
    settings.setValue(QStringLiteral("gusu/debug/adapter"), gdb);
    settings.setValue(QStringLiteral("gusu/debug/adapterArguments"),
                      QStringList { QStringLiteral("-i=dap"), QStringLiteral("-q") });
    settings.sync();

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
    bool stopped = false;
    bool ended = false;
    QString stopReason;
    QStringList errors;
    QObject::connect(service, &SuDebugService::sessionStarted, &app, [&started]()
    {
        started = true;
    });
    QObject::connect(service, &SuDebugService::stopped, &app, [&stopped, &stopReason](const QString& reason)
    {
        stopped = true;
        stopReason = reason;
    });
    QObject::connect(service, &SuDebugService::sessionEnded, &app, [&ended]()
    {
        ended = true;
    });
    QObject::connect(service, &SuDebugService::errorOccurred, &app, [&errors](const QString& message)
    {
        errors.append(message);
    });

    service->breakpoints()->clear();
    if (supportsStopOnEntry)
    {
        SuDebugLaunchRequest request;
        request.mode = SuDebugLaunchRequest::Mode::Launch;
        request.program = debuggee;
        request.stopOnEntry = true;
        check(service->startSession(nullptr, request), QStringLiteral("the service starts a real gdb session"));
        check(waitFor(
                  [&started]()
        {
            return started;
        }, 15000),
              QStringLiteral("the service session starts after configurationDone"));
        check(waitFor(
                  [&stopped]()
        {
            return stopped;
        }, 10000),
              QStringLiteral("gdb stops at entry through the service"));
        check(errors.isEmpty(),
              QStringLiteral("the service reports no error: %1").arg(errors.join(QStringLiteral(" | "))));

        service->stopSession();
        check(waitFor(
                  [&ended]()
        {
            return ended;
        }, 5000),
              QStringLiteral("the real session ends"));
    }
    else
    {
        QTextStream { stdout } << "skip: gdb 15's DAP has no stopOnEntry option\n";
    }

    // A debuggee that runs to completion must close the session without an explicit Stop.
    started = false;
    stopped = false;
    ended = false;
    stopReason.clear();
    SuDebugLaunchRequest exitRequest;
    exitRequest.mode = SuDebugLaunchRequest::Mode::Launch;
    exitRequest.program = debuggee;
    exitRequest.stopOnEntry = false;
    exitRequest.stopAtMain = false;
    check(service->startSession(nullptr, exitRequest), QStringLiteral("the run-to-exit session starts"));
    check(waitFor(
              [&ended]()
    {
        return ended;
    }, 10000),
          QStringLiteral("the session ends when the debuggee exits"));
    check(!service->isActive(), QStringLiteral("the service is inactive after the debuggee exits"));

    // A source breakpoint must stop the real debuggee before main returns.
    const QString compiler = QStandardPaths::findExecutable(QStringLiteral("g++"));
    if (!compiler.isEmpty())
    {
        QTemporaryDir directory;
        const QString sourcePath = directory.path() + QStringLiteral("/hello.cpp");
        const QString binaryPath = directory.path() + QStringLiteral("/hello") + gusuTestExecutableSuffix();
        QFile sourceFile { sourcePath };
        check(sourceFile.open(QIODevice::WriteOnly | QIODevice::Truncate),
              QStringLiteral("the debuggee source is writable"));
        sourceFile.write("int main()\n{\n    int value = 1;\n    return value;\n}\n");
        sourceFile.close();

        QProcess compile;
        compile.start(compiler,
                      { QStringLiteral("-g"), QStringLiteral("-O0"), sourcePath, QStringLiteral("-o"), binaryPath });
        check(compile.waitForFinished(30000) && compile.exitCode() == 0,
              QStringLiteral("the debuggee compiles with -g"));

        // The default main breakpoint must stop at the first user line.
        service->breakpoints()->clear();
        started = false;
        stopped = false;
        ended = false;
        stopReason.clear();
        SuDebugLaunchRequest mainRequest;
        mainRequest.mode = SuDebugLaunchRequest::Mode::Launch;
        mainRequest.program = binaryPath;
        mainRequest.workingDirectory = directory.path();
        mainRequest.stopOnEntry = false;
        mainRequest.stopAtMain = true;
        check(service->startSession(nullptr, mainRequest), QStringLiteral("the main-stop session starts"));
        check(waitFor(
                  [&]()
        {
            return stopped && service->session() && !service->session()->frames().isEmpty();
        }, 10000),
              QStringLiteral("the debuggee stops at main"));
        check(stopReason.contains(QStringLiteral("breakpoint")),
              QStringLiteral("the main stop is a breakpoint, got '%1'").arg(stopReason));
        const QList<SuDebugFrame> mainFrames =
            service->session() ? service->session()->frames() : QList<SuDebugFrame> {};
        check(!mainFrames.isEmpty() && mainFrames.first().name == QStringLiteral("main") &&
                  gusuTestSamePath(mainFrames.first().path, sourcePath),
              QStringLiteral("the main stop points at the source"));
        service->stopSession();
        check(waitFor(
                  [&ended]()
        {
            return ended;
        }, 5000),
              QStringLiteral("the main-stop session ends"));

        service->breakpoints()->clear();
        // Stop after `int value = 1;` has run, so the console can evaluate `value` below.
        service->breakpoints()->addBreakpoint(sourcePath, 4);
        started = false;
        stopped = false;
        ended = false;
        stopReason.clear();
        SuDebugLaunchRequest breakpointRequest;
        breakpointRequest.mode = SuDebugLaunchRequest::Mode::Launch;
        breakpointRequest.program = binaryPath;
        breakpointRequest.workingDirectory = directory.path();
        breakpointRequest.stopOnEntry = false;
        breakpointRequest.stopAtMain = false;
        check(service->startSession(nullptr, breakpointRequest), QStringLiteral("the breakpoint session starts"));
        check(waitFor(
                  [&started]()
        {
            return started;
        }, 15000),
              QStringLiteral("the breakpoint session reaches Running"));
        check(waitFor(
                  [&]()
        {
            return stopped && service->session() && !service->session()->frames().isEmpty();
        }, 10000),
              QStringLiteral("the debuggee stops at the source breakpoint"));
        check(stopReason.contains(QStringLiteral("breakpoint")),
              QStringLiteral("the stop reason is breakpoint, got '%1'").arg(stopReason));
        const QList<SuDebugFrame> frames = service->session() ? service->session()->frames() : QList<SuDebugFrame> {};
        check(!frames.isEmpty() && gusuTestSamePath(frames.first().path, sourcePath) && frames.first().line == 4,
              QStringLiteral("the stack points at the breakpoint source line"));

        // Debugger Console evaluation must work on GDB too (DBG-002): GDB runs DAP's "repl"
        // context as a CLI command, so the session asks for an expression context instead.
        if (service->session())
        {
            bool evaluated = false;
            QString evaluatedResult;
            QString evaluatedError;
            const auto recordEvaluation =
                [&](const QString&, const QString& result, const QString&, const QString& error)
            {
                evaluated = true;
                evaluatedResult = result;
                evaluatedError = error;
            };
            const QMetaObject::Connection evaluateConnection =
                QObject::connect(service->session(), &SuDebugSession::evaluated, &app, recordEvaluation);
            service->session()->evaluate(QStringLiteral("value+9"));
            check(waitFor(
                      [&evaluated]()
            {
                return evaluated;
            }, 10000),
                  QStringLiteral("GDB answers an expression typed in the Debugger Console"));
            QObject::disconnect(evaluateConnection);
            check(evaluatedError.isEmpty() && evaluatedResult == QStringLiteral("10"),
                  QStringLiteral("value+9 evaluates to 10, got '%1' (%2)").arg(evaluatedResult, evaluatedError));
        }

        service->stopSession();
        check(waitFor(
                  [&ended]()
        {
            return ended;
        }, 5000),
              QStringLiteral("the breakpoint session ends"));

        // The debuggee's own stdout reaches the service with the `stdout` category, which is
        // what the Run console page consumes; it must not be mixed with the adapter console.
        const QString printerSource = directory.path() + QStringLiteral("/printer.cpp");
        const QString binaryPathPrinter = directory.path() + QStringLiteral("/printer") + gusuTestExecutableSuffix();
        QFile printerFile { printerSource };
        if (printerFile.open(QIODevice::WriteOnly | QIODevice::Truncate))
        {
            printerFile.write("#include <cstdio>\nint main()\n{\n    std::printf(\"hello from debuggee\\n\");\n"
                              "    std::fflush(stdout);\n    return 0;\n}\n");
            printerFile.close();
        }
        QProcess compilePrinter;
        compilePrinter.start(compiler, { QStringLiteral("-g"), QStringLiteral("-O0"), printerSource,
                                         QStringLiteral("-o"), binaryPathPrinter });
        check(compilePrinter.waitForFinished(30000) && compilePrinter.exitCode() == 0,
              QStringLiteral("the printing debuggee compiles"));

        QStringList stdoutChunks;
        QStringList allChunks;
        const auto outputConnection =
            QObject::connect(service, &SuDebugService::output, &app,
                             [&stdoutChunks, &allChunks](const QString& category, const QString& text)
        {
            allChunks.append(category + QLatin1Char { ':' } + text);
            if (category == QStringLiteral("stdout"))
            {
                stdoutChunks.append(text);
            }
        });

        service->breakpoints()->clear();
        started = false;
        stopped = false;
        ended = false;
        SuDebugLaunchRequest printRequest;
        printRequest.mode = SuDebugLaunchRequest::Mode::Launch;
        printRequest.program = binaryPathPrinter;
        printRequest.workingDirectory = directory.path();
        printRequest.stopOnEntry = false;
        printRequest.stopAtMain = false;
        check(service->startSession(nullptr, printRequest), QStringLiteral("the printing session starts"));
        check(waitFor(
                  [&ended]()
        {
            return ended;
        }, 10000),
              QStringLiteral("the printing session ends when the debuggee exits"));
        QObject::disconnect(outputConnection);
        check(stdoutChunks.join(QString()).contains(QStringLiteral("hello from debuggee")),
              QStringLiteral("the debuggee's stdout arrives with category stdout: %1")
                  .arg(allChunks.join(QStringLiteral(" | "))));
    }

    SuServices::shutdown();
    if (failures == 0)
    {
        QTextStream { stdout } << "passed\n";
    }
    return failures == 0 ? 0 : 1;
}
