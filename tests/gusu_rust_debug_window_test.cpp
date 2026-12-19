// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// Rust debug at the window level: a session started with the Rust window as origin makes the
// window switch to gusu.SuRustDebugPerspective. The service/perspective pieces are covered by
// their own tests; this one checks the user-visible wiring between them.
// Skips (exit 77) when lldb or lldb-dap is unavailable.

#include "SuDebugService.h"
#include "SuDebuggerEntry.h"
#include "SuDebuggerStore.h"
#include "SuRustPerspectiveTypes.h"
#include "SuServices.h"
#include "SuWindow.h"
#include "SuWindowCreator.h"

#include <QApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QStandardPaths>
#include <QTextStream>
#include <QThread>

#include <QcwPerspective.h>
#include <QcwPluginLoader.h>
#include <QcwPluginManager.h>
#include <QcwSettings.h>
#include <QcwWindow.h>

#include <functional>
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

bool load(const QString& fileName)
{
    return QcwPluginLoader::loadPlugin(QDir { QStringLiteral(GUSU_PLUGIN_DIR) }.filePath(fileName));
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

void spin(int ms)
{
    waitFor([]()
    {
        return false;
    }, ms);
}
} // namespace

int main(int argc, char** argv)
{
    QApplication app { argc, argv };
    QCoreApplication::setApplicationName(QStringLiteral("gusu-rust-debug-window-test"));
    QApplication::setApplicationDisplayName(QStringLiteral("Gusu Rust IDE"));

    const QString lldb = QStandardPaths::findExecutable(QStringLiteral("lldb"));
    const QString lldbDap = QStandardPaths::findExecutable(QStringLiteral("lldb-dap"));
    if (lldb.isEmpty() || lldbDap.isEmpty())
    {
        QTextStream { stdout } << "skip: lldb/lldb-dap are not available\n";
        return 77;
    }

    const QStringList plugins {
        QStringLiteral("libgsgenericeditor.so"),        QStringLiteral("libgseditorservice.so"),
        QStringLiteral("libgsrusteditor.so"),           QStringLiteral("libgsoutline.so"),
        QStringLiteral("libgsproblemsview.so"),         QStringLiteral("libgssearchresultsview.so"),
        QStringLiteral("libgsvcschangesview.so"),       QStringLiteral("libgsvcshistoryview.so"),
        QStringLiteral("libgsbuildconsole.so"),         QStringLiteral("libgsrunconsole.so"),
        QStringLiteral("libgsexecutablesview.so"),      QStringLiteral("libgsrustperspective.so"),
        QStringLiteral("libgsrustprojectview.so"),      QStringLiteral("libgsrustwindow.so"),
        QStringLiteral("libgsdebugservice.so"),         QStringLiteral("libgsdebugview.so"),
        QStringLiteral("libgsvariablesview.so"),        QStringLiteral("libgsregistersview.so"),
        QStringLiteral("libgsbreakpointsview.so"),      QStringLiteral("libgsdebugconsole.so"),
        QStringLiteral("libgsrustdebugperspective.so"),
    };
    for (const QString& plugin : plugins)
    {
        check(load(plugin), QStringLiteral("%1 loads").arg(plugin));
    }

    QString error;
    check(SuServices::startEager(&error), QStringLiteral("services start: %1").arg(error));

    auto* creator = QcwPluginManager::instance()->getPluginT<SuWindowCreator>(QStringLiteral("gusu.SuRustWindow"));
    check(creator != nullptr, QStringLiteral("the gusu.SuRustWindow creator is registered"));
    if (!creator)
    {
        return 1;
    }

    std::unique_ptr<SuWindow> window { creator->create() };
    check(window != nullptr, QStringLiteral("the Rust window is created"));
    if (!window)
    {
        return 1;
    }
    window->setId(QStringLiteral("rust-debug-window-test"));
    window->setupUi();
    window->resize(1200, 800);
    window->show();
    // SuIdeWindow connects to the debug service from a zero-delay timer after setupUi; let it
    // run before starting the session.
    spin(200);
    check(window->currentPerspective() != nullptr &&
              window->currentPerspective()->type() == QString(SuRustPerspectiveTypes::Rust),
          QStringLiteral("the window starts in the Rust main perspective"));

    auto* service = SuServices::get<SuDebugService>();
    check(service != nullptr, QStringLiteral("the debug service is reachable"));
    if (!service)
    {
        SuServices::shutdown();
        return 1;
    }

    QSettings settings = QcwSettings::get();
    settings.remove(QStringLiteral("gusu/debug/adapter"));
    settings.remove(QStringLiteral("gusu/debug/adapterArguments"));
    settings.sync();

    SuDebuggerEntry debugger;
    debugger.id = QStringLiteral("manual/rust-lldb-window-test");
    debugger.name = QStringLiteral("Rust LLDB DAP");
    debugger.path = lldb;
    debugger.type = QStringLiteral("LLDB");
    debugger.adapterProgram = lldbDap;
    debugger.adapterArguments = { QStringLiteral("--no-lldbinit") };
    debugger.dapSupported = true;
    debugger.source = QStringLiteral("manual");
    SuDebuggerStore::setEntries(QStringLiteral("rust"), { debugger });
    SuDebuggerStore::setDefaultId(QStringLiteral("rust"), debugger.id);

    bool started = false;
    bool ended = false;
    QStringList errors;
    QObject::connect(service, &SuDebugService::sessionStarted, &app, [&started]()
    {
        started = true;
    });
    QObject::connect(service, &SuDebugService::sessionEnded, &app, [&ended]()
    {
        ended = true;
    });
    QObject::connect(service, &SuDebugService::errorOccurred, &app, [&errors](const QString& message)
    {
        errors.append(message);
    });

    SuDebugLaunchRequest request;
    request.mode = SuDebugLaunchRequest::Mode::Launch;
    request.program = QStringLiteral("/bin/true");
    request.workingDirectory = QStringLiteral("/tmp");
    request.stopOnEntry = true;
    request.adapterScope = QStringLiteral("rust");
    request.debuggerId = debugger.id;
    check(service->startSession(window.get(), request),
          QStringLiteral("the service accepts a debug launch from the Rust window"));

    const auto onDebugPerspective = [&window]()
    {
        const QcwPerspective* perspective = window->currentPerspective();
        return perspective && perspective->type() == QString(SuRustPerspectiveTypes::RustDebug);
    };
    check(waitFor(onDebugPerspective, 5000), QStringLiteral("the window switches to the Rust debug perspective"));

    check(waitFor(
              [&started]()
    {
        return started;
    }, 15000),
          QStringLiteral("the lldb-dap session starts (errors: %1)").arg(errors.join(QStringLiteral(" | "))));
    check(errors.isEmpty(), QStringLiteral("no debug session error: %1").arg(errors.join(QStringLiteral(" | "))));

    service->stopSession();
    check(waitFor(
              [&ended]()
    {
        return ended;
    }, 5000),
          QStringLiteral("the debug session stops"));

    SuDebuggerStore::setEntries(QStringLiteral("rust"), {});
    SuDebuggerStore::setDefaultId(QStringLiteral("rust"), {});
    settings.remove(QStringLiteral("gusu/debug/rust"));
    settings.sync();
    SuServices::shutdown();
    return failures == 0 ? 0 : 1;
}
