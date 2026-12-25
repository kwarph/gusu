// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// gsdebug: SuDebugService registration, breakpoint delivery before configurationDone, session
// lifecycle and the editor gutter projection. Uses the same fake DAP adapter as the client test.

#include "SuBreakpointManager.h"
#include "SuDebugService.h"
#include "SuDebuggerEntry.h"
#include "SuDebuggerStore.h"
#include "SuPlainTextViewer.h"
#include "SuServices.h"
#include "SuTextEditor.h"

#include <QApplication>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QSettings>
#include <QStandardPaths>
#include <QStringList>
#include <QTemporaryDir>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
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
    QCoreApplication::setApplicationName(QStringLiteral("gusu-debug-plugin-test"));
    QCoreApplication::setOrganizationName(QStringLiteral("gusu"));

    const QString python = QStandardPaths::findExecutable(QStringLiteral("python3"));
    const QString script = QStringLiteral(GUSU_SOURCE_DIR) + QStringLiteral("/tests/fake_dap_adapter.py");
    if (python.isEmpty() || !QFileInfo::exists(script))
    {
        QTextStream { stdout } << "skip: python3 or the fake adapter is unavailable\n";
        return 77;
    }

    const QString pluginDirectory = QStringLiteral(GUSU_PLUGIN_DIR);
    check(QcwPluginLoader::loadPlugin(pluginDirectory + QStringLiteral("/libgsdebugservice.so")),
          QStringLiteral("the debug plugin loads"));

    QSettings settings = QcwSettings::get();
    settings.setValue(QStringLiteral("gusu/debug/adapter"), python);
    settings.setValue(QStringLiteral("gusu/debug/adapterArguments"), QStringList { script });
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

    QTemporaryDir directory;
    const QString sourcePath = directory.path() + QStringLiteral("/main.cpp");
    QFile source { sourcePath };
    check(source.open(QIODevice::WriteOnly | QIODevice::Truncate), QStringLiteral("the source file opens"));
    source.write("int main()\n{\n    return 0;\n}\n");
    source.close();

    service->breakpoints()->clear();
    const QString breakpointId = service->breakpoints()->addBreakpoint(sourcePath, 3, QStringLiteral("x > 0"));
    check(!breakpointId.isEmpty(), QStringLiteral("a breakpoint is stored"));

    bool sessionStarted = false;
    bool sessionEnded = false;
    QStringList startPhases;
    QStringList output;
    QStringList errors;
    QObject::connect(service, &SuDebugService::sessionStarting, &app, [&startPhases]()
    {
        startPhases.append(QStringLiteral("starting"));
    });
    QObject::connect(service, &SuDebugService::sessionStarted, &app, [&sessionStarted, &startPhases]()
    {
        sessionStarted = true;
        startPhases.append(QStringLiteral("started"));
    });
    QObject::connect(service, &SuDebugService::sessionEnded, &app, [&sessionEnded]()
    {
        sessionEnded = true;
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
    request.program = QStringLiteral("/bin/true");
    request.workingDirectory = directory.path();
    check(service->startSession(nullptr, request), QStringLiteral("the service accepts a local launch"));
    check(waitFor(
              [&]()
    {
        return sessionStarted;
    }),
          QStringLiteral("the session starts after configurationDone"));
    check(startPhases.indexOf(QStringLiteral("starting")) >= 0 &&
              startPhases.indexOf(QStringLiteral("starting")) < startPhases.indexOf(QStringLiteral("started")),
          QStringLiteral("the service announces the starting state before sessionStarted"));
    check(service->isActive(), QStringLiteral("the service reports an active session"));
    check(output.join(QString()).contains(QStringLiteral("breakpoints 1")),
          QStringLiteral("the configured breakpoint reaches the adapter: %1").arg(output.join(QStringLiteral(" | "))));
    check(output.join(QString()).contains(QStringLiteral("function breakpoints 1 main")),
          QStringLiteral("the service asks the adapter to stop at main"));
    check(output.join(QString()).contains(QStringLiteral("configured")),
          QStringLiteral("configurationDone follows the breakpoint"));
    check(errors.isEmpty(), QStringLiteral("the session reports no error: %1").arg(errors.join(QStringLiteral(" | "))));

    // The editor gutter is a consumer of the same manager.
    SuTextEditor editor;
    editor.resize(640, 480);
    editor.openPath(sourcePath);
    editor.show();
    QCoreApplication::processEvents();
    auto* viewer = editor.findChild<SuPlainTextViewer*>();
    check(viewer != nullptr, QStringLiteral("the editor exposes its plain-text viewer"));
    if (viewer)
    {
        check(viewer->diagnosticsColumnVisible(), QStringLiteral("the breakpoint gutter is reserved"));
        const QList<SuGutterMark> marks = viewer->gutterMarks(QStringLiteral("breakpoints"));
        check(marks.size() == 1 && marks.first().block == 2,
              QStringLiteral("the breakpoint appears as a gutter mark on its block"));
        check(marks.first().icon == QStringLiteral("debug-breakpoint-conditional"),
              QStringLiteral("a conditional breakpoint uses the conditional icon"));
        check(marks.first().size == 16, QStringLiteral("the breakpoint gutter token is 16 px"));

        // Inserting source lines above the breakpoint moves it with its source line.
        QTextCursor shift { editor.document() };
        shift.movePosition(QTextCursor::Start);
        shift.insertText(QStringLiteral("// one\n// two\n"));
        QCoreApplication::processEvents();
        const QList<SuBreakpoint> afterShift = service->breakpoints()->breakpointsForPath(sourcePath);
        check(afterShift.size() == 1 && afterShift.first().line == 5,
              QStringLiteral("inserting two lines above moves the breakpoint from 3 to 5"));
        const QList<SuGutterMark> shiftedMarks = viewer->gutterMarks(QStringLiteral("breakpoints"));
        check(shiftedMarks.size() == 1 && shiftedMarks.first().block == 4,
              QStringLiteral("the gutter mark follows the shifted breakpoint"));

        editor.document()->undo();
        QCoreApplication::processEvents();
        const QList<SuBreakpoint> afterUndo = service->breakpoints()->breakpointsForPath(sourcePath);
        const QList<SuGutterMark> undoMarks = viewer->gutterMarks(QStringLiteral("breakpoints"));
        check(afterUndo.size() == 1 && afterUndo.first().line == 3 && undoMarks.size() == 1 &&
                  undoMarks.first().block == 2,
              QStringLiteral("undo restores the original breakpoint line"));

        // Editing the anchored line itself keeps the breakpoint on that line.
        QTextCursor sameLine { editor.document() };
        sameLine.setPosition(editor.document()->findBlockByNumber(2).position());
        sameLine.insertText(QStringLiteral("x"));
        QCoreApplication::processEvents();
        const QList<SuBreakpoint> afterSameLine = service->breakpoints()->breakpointsForPath(sourcePath);
        check(afterSameLine.size() == 1 && afterSameLine.first().line == 3,
              QStringLiteral("editing the breakpoint line keeps the breakpoint on it"));

        service->breakpoints()->removeBreakpoint(breakpointId);
        QCoreApplication::processEvents();
        check(viewer->gutterMarks(QStringLiteral("breakpoints")).isEmpty(),
              QStringLiteral("removing the breakpoint clears the gutter mark"));
    }

    service->stopSession();
    check(waitFor(
              [&sessionEnded]()
    {
        return sessionEnded;
    }),
          QStringLiteral("stopping ends the service session"));
    check(!service->isActive(), QStringLiteral("the service is inactive after stop"));

    sessionStarted = false;
    sessionEnded = false;
    SuDebugLaunchRequest attach;
    attach.mode = SuDebugLaunchRequest::Mode::Attach;
    attach.processId = 4242;
    check(service->startSession(nullptr, attach), QStringLiteral("the service accepts an attach request"));
    check(waitFor(
              [&sessionStarted]()
    {
        return sessionStarted;
    }),
          QStringLiteral("the attach session starts"));
    check(waitFor(
              [&output]()
    {
        return output.join(QString()).contains(QStringLiteral("fake attached 4242"));
    }),
          QStringLiteral("attach reaches the adapter with the process id"));
    service->stopSession();
    check(waitFor(
              [&sessionEnded]()
    {
        return sessionEnded;
    }),
          QStringLiteral("the attach session stops"));

    // GDB sends initialized before launch and starts the inferior as soon as launch arrives.
    // The service must therefore send both source and main breakpoints before launch; the
    // preload evaluate has to precede them so the symbols are known.
    {
        const QString wrapperPath = directory.path() + QStringLiteral("/gdb-fake");
        QFile wrapper { wrapperPath };
        check(wrapper.open(QIODevice::WriteOnly | QIODevice::Truncate),
              QStringLiteral("the GDB-named adapter wrapper is writable"));
        wrapper.write(QStringLiteral("#!/bin/sh\nexec \"%1\" \"%2\" --echo-evaluate \"$@\"\n")
                          .arg(python, script)
                          .toUtf8());
        wrapper.close();
        check(QFile::setPermissions(wrapperPath, QFileDevice::ReadOwner | QFileDevice::WriteOwner |
                                                     QFileDevice::ExeOwner),
              QStringLiteral("the GDB-named adapter wrapper is executable"));

        settings.setValue(QStringLiteral("gusu/debug/adapter"), wrapperPath);
        settings.setValue(QStringLiteral("gusu/debug/adapterArguments"), QStringList {});
        settings.sync();

        service->breakpoints()->clear();
        const QString gdbBreakpointId = service->breakpoints()->addBreakpoint(sourcePath, 3);
        sessionStarted = false;
        sessionEnded = false;
        output.clear();
        errors.clear();

        SuDebugLaunchRequest gdbRequest;
        gdbRequest.mode = SuDebugLaunchRequest::Mode::Launch;
        gdbRequest.program = QStringLiteral("/bin/true");
        gdbRequest.workingDirectory = directory.path();
        gdbRequest.stopAtMain = true;
        check(service->startSession(nullptr, gdbRequest), QStringLiteral("the GDB-ordered session starts"));
        check(waitFor(
                  [&]()
        {
            return sessionStarted && output.join(QString()).contains(QStringLiteral("configured"));
        }),
              QStringLiteral("the GDB-ordered session reaches Running"));

        const QString order = output.join(QString());
        const int preloadIndex = order.indexOf(QStringLiteral("evaluate file"));
        const int breakpointIndex = order.indexOf(QStringLiteral("breakpoints 1"));
        const int functionIndex = order.indexOf(QStringLiteral("function breakpoints 1 main"));
        const int launchIndex = order.indexOf(QStringLiteral("fake launch started"));
        check(preloadIndex >= 0 && breakpointIndex >= 0 && preloadIndex < breakpointIndex,
              QStringLiteral("the GDB symbol preload precedes breakpoints: %1").arg(order));
        check(breakpointIndex >= 0 && functionIndex >= 0 && launchIndex >= 0 &&
                  breakpointIndex < launchIndex && functionIndex < launchIndex,
              QStringLiteral("the service sends source and main breakpoints before launch: %1").arg(order));
        check(errors.isEmpty(), QStringLiteral("the GDB-ordered session reports no error: %1")
                                    .arg(errors.join(QStringLiteral(" | "))));

        service->stopSession();
        check(waitFor(
                  [&sessionEnded]()
        {
            return sessionEnded;
        }),
              QStringLiteral("the GDB-ordered session stops"));
        service->breakpoints()->removeBreakpoint(gdbBreakpointId);

        settings.setValue(QStringLiteral("gusu/debug/adapter"), python);
        settings.setValue(QStringLiteral("gusu/debug/adapterArguments"), QStringList { script });
        settings.sync();
    }

    // A project's Debugger page selection reaches the service without gusu/debug/adapter:
    // the request carries the scope and the entry id from GusuProject.ini.
    settings.remove(QStringLiteral("gusu/debug/adapter"));
    settings.remove(QStringLiteral("gusu/debug/adapterArguments"));
    settings.sync();
    SuDebuggerEntry projectDebugger;
    projectDebugger.id = QStringLiteral("manual/fake-adapter");
    projectDebugger.name = QStringLiteral("Fake adapter");
    projectDebugger.path = python;
    projectDebugger.type = QStringLiteral("GDB");
    projectDebugger.adapterProgram = python;
    projectDebugger.adapterArguments = { script };
    projectDebugger.dapSupported = true;
    projectDebugger.source = QStringLiteral("manual");
    SuDebuggerStore::setEntries(QStringLiteral("cpp"), { projectDebugger });
    SuDebuggerStore::setDefaultId(QStringLiteral("cpp"), projectDebugger.id);

    sessionStarted = false;
    sessionEnded = false;
    output.clear();
    errors.clear();
    SuDebugLaunchRequest scoped;
    scoped.mode = SuDebugLaunchRequest::Mode::Launch;
    scoped.program = QStringLiteral("/bin/true");
    scoped.workingDirectory = directory.path();
    scoped.adapterScope = QStringLiteral("cpp");
    scoped.debuggerId = projectDebugger.id;
    check(service->startSession(nullptr, scoped), QStringLiteral("the project debugger starts a session"));
    check(waitFor(
              [&sessionStarted]()
    {
        return sessionStarted;
    }),
          QStringLiteral("the project debugger session starts"));
    check(output.join(QString()).contains(QStringLiteral("configured")),
          QStringLiteral("the project debugger adapter receives configurationDone"));
    service->stopSession();
    check(waitFor(
              [&sessionEnded]()
    {
        return sessionEnded;
    }),
          QStringLiteral("the project debugger session stops"));
    settings.remove(QStringLiteral("gusu/debug/cpp"));
    settings.sync();

    SuServices::shutdown();
    if (failures == 0)
    {
        QTextStream { stdout } << "passed\n";
    }
    return failures == 0 ? 0 : 1;
}
