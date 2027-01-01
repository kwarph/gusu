// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// Optional end-to-end Rust debug check: build a Cargo binary and debug it through lldb-dap.
// The rust debugger store is left empty so the service's lazy discovery must choose LLDB;
// a source breakpoint at main.rs:7 must stop on the Rust frame. Skips (exit 77) when cargo,
// lldb or lldb-dap is unavailable.

#include "TestPluginPaths.h"
#include "TestTools.h"
#include "SuBreakpointManager.h"
#include "SuDebugService.h"
#include "SuDebugSession.h"
#include "SuDebuggerEntry.h"
#include "SuDebuggerStore.h"
#include "SuServices.h"

#include <QApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>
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

bool writeFile(const QString& path, const QByteArray& contents)
{
    QDir {}.mkpath(QFileInfo { path }.absolutePath());
    QFile file { path };
    return file.open(QIODevice::WriteOnly | QIODevice::Truncate) && file.write(contents) == contents.size();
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
    QCoreApplication::setApplicationName(QStringLiteral("gusu-rust-debug-test"));
    QCoreApplication::setOrganizationName(QStringLiteral("gusu"));

    const QString cargo = QStandardPaths::findExecutable(QStringLiteral("cargo"));
    const QString lldb = QStandardPaths::findExecutable(QStringLiteral("lldb"));
    const QString lldbDap = QStandardPaths::findExecutable(QStringLiteral("lldb-dap"));
    if (cargo.isEmpty() || lldb.isEmpty() || lldbDap.isEmpty())
    {
        QTextStream { stdout } << "skip: cargo, lldb or lldb-dap is not available\n";
        return 77;
    }

    QTemporaryDir directory;
    if (!directory.isValid())
    {
        QTextStream { stderr } << "FAIL: cannot create a temporary directory\n";
        return 1;
    }

    const QString projectDirectory = directory.path() + QStringLiteral("/project");
    const QString buildDirectory = directory.path() + QStringLiteral("/target");
    check(writeFile(projectDirectory + QStringLiteral("/Cargo.toml"),
                    QByteArrayLiteral("[package]\nname = \"rust-debug-demo\"\nversion = \"0.1.0\"\n"
                                      "edition = \"2021\"\n\n[dependencies]\n")),
          QStringLiteral("the Cargo manifest is written"));
    check(writeFile(projectDirectory + QStringLiteral("/src/main.rs"),
                    QByteArrayLiteral("fn helper(value: u32) -> u32 {\n"
                                      "    value + 1\n"
                                      "}\n\n"
                                      "fn main() {\n"
                                      "    let value = 41_u32;\n"
                                      "    let answer = helper(value);\n"
                                      "    println!(\"{}\", answer);\n"
                                      "}\n")),
          QStringLiteral("the Rust fixture is written"));

    QProcess build;
    build.setWorkingDirectory(projectDirectory);
    build.start(cargo, QStringList { QStringLiteral("build"), QStringLiteral("--manifest-path"),
                                     projectDirectory + QStringLiteral("/Cargo.toml"), QStringLiteral("--target-dir"),
                                     buildDirectory });
    check(build.waitForStarted(10000) && build.waitForFinished(120000), QStringLiteral("the cargo build runs"));
    check(build.exitStatus() == QProcess::NormalExit && build.exitCode() == 0,
          QStringLiteral("the cargo build succeeds: %1")
              .arg(QString::fromLocal8Bit(build.readAllStandardError()).trimmed()));
    const QString program = buildDirectory + QStringLiteral("/debug/rust-debug-demo") + gusuTestExecutableSuffix();
    check(QFileInfo { program }.isExecutable(), QStringLiteral("Cargo produced the debug binary"));

    QcwSettings::get().remove(QStringLiteral("gusu/debug/adapter"));
    QcwSettings::get().remove(QStringLiteral("gusu/debug/adapterArguments"));
    SuDebuggerStore::setEntries(QStringLiteral("rust"), {});
    SuDebuggerStore::setDefaultId(QStringLiteral("rust"), {});
    QcwSettings::get().sync();

    const QString pluginDirectory = QStringLiteral(GUSU_PLUGIN_DIR);
    check(loadGusuTestPlugin(pluginDirectory + QStringLiteral("/gsdebugservice")),
          QStringLiteral("the debug plugin loads"));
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

    auto* breakpoints = service->breakpoints();
    check(breakpoints != nullptr, QStringLiteral("the breakpoint manager is reachable"));
    QString breakpointId;
    if (breakpoints)
    {
        breakpoints->clear();
        breakpointId = breakpoints->addBreakpoint(projectDirectory + QStringLiteral("/src/main.rs"), 7, {}, {},
                                                  QStringLiteral("    let answer = helper(value);"));
        check(!breakpointId.isEmpty(), QStringLiteral("a Rust source breakpoint is added"));
    }

    SuDebugLaunchRequest request;
    request.mode = SuDebugLaunchRequest::Mode::Launch;
    request.program = program;
    request.workingDirectory = projectDirectory;
    request.stopOnEntry = false;
    request.stopAtMain = false;
    request.adapterScope = QStringLiteral("rust");
    check(service->startSession(nullptr, request), QStringLiteral("the service accepts the Rust launch"));

    // The store was empty; startSession must have discovered the installed debuggers and
    // chosen LLDB/lldb-dap for the rust scope.
    const SuDebuggerEntry discovered = SuDebuggerStore::defaultEntry(QStringLiteral("rust"));
    check(discovered.type == QStringLiteral("LLDB") && discovered.dapSupported,
          QStringLiteral("the lazy discovery picks lldb-dap for Rust: %1").arg(discovered.name));
    const bool sessionStarted = waitFor([&started]()
    {
        return started;
    }, 20000);
    check(sessionStarted,
          QStringLiteral("the Rust lldb-dap session starts (errors: %1)").arg(errors.join(QStringLiteral(" | "))));
    if (!sessionStarted)
    {
        QTextStream { stderr } << "lldb-dap output: " << output.join(QString()).right(2000) << '\n';
    }
    check(errors.isEmpty(), QStringLiteral("no Rust debug session error: %1").arg(errors.join(QStringLiteral(" | "))));
    check(waitFor(
              [&stopped]()
    {
        return stopped;
    }, 15000),
          QStringLiteral("the session stops on the Rust source breakpoint"));

    auto* session = service->session();
    check(session != nullptr && session->currentThreadId() > 0, QStringLiteral("the session has a current thread"));
    if (session)
    {
        session->requestFrames(session->currentThreadId());
        check(waitFor(
                  [session]()
        {
            return !session->frames().isEmpty();
        }, 10000),
              QStringLiteral("the stopped session reports a stack frame"));
        const QList<SuDebugFrame> frames = session->frames();
        check(!frames.isEmpty() &&
                  gusuTestSamePath(frames.first().path, projectDirectory + QStringLiteral("/src/main.rs")) &&
                  frames.first().line == 7,
              QStringLiteral("the session stops on the Rust source breakpoint: %1:%2")
                  .arg(frames.isEmpty() ? QString() : frames.first().path)
                  .arg(frames.isEmpty() ? 0 : frames.first().line));
#if defined(Q_OS_WIN)
        // Windows Cargo builds default to the MSVC toolchain, whose PDB debug info LLDB
        // supports only partially. LLVM 20's lldb-dap crashes while stepping such a Rust
        // binary, so keep the launch, breakpoint and frame checks and leave stepping to the
        // C/C++ lldb-dap test.
        QTextStream { stdout } << "skip: Step Over for a Windows Rust/PDB target (lldb-dap crash)\n";
#else
        stopped = false;
        continued = false;
        session->stepOver();
        check(waitFor(
                  [&continued]()
        {
            return continued;
        }, 5000),
              QStringLiteral("Step Over reaches the lldb-dap adapter"));
        check(waitFor(
                  [&stopped, &ended]()
        {
            return stopped || ended;
        }, 5000),
              QStringLiteral("the stepped session settles on a stop or exit"));
#endif
    }

    service->stopSession();
    check(waitFor(
              [&ended]()
    {
        return ended;
    }, 5000),
          QStringLiteral("the Rust session stops"));
    check(errors.isEmpty(),
          QStringLiteral("no error after the session stops: %1").arg(errors.join(QStringLiteral(" | "))));

    if (breakpoints)
    {
        breakpoints->clear();
    }
    SuDebuggerStore::setEntries(QStringLiteral("rust"), {});
    SuDebuggerStore::setDefaultId(QStringLiteral("rust"), {});
    QcwSettings::get().sync();
    SuServices::shutdown();
    return failures == 0 ? 0 : 1;
}
