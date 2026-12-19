// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// SuDebugSession: threads -> stack -> scopes, lazy variables, stale-response invalidation and
// run control, against the fake DAP adapter.

#include "SuDapClient.h"
#include "SuDebugSession.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFileInfo>
#include <QStandardPaths>
#include <QTextStream>
#include <QThread>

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
    QCoreApplication app { argc, argv };
    QCoreApplication::setApplicationName(QStringLiteral("gusu-debug-session-test"));
    QCoreApplication::setOrganizationName(QStringLiteral("gusu"));

    const QString python = QStandardPaths::findExecutable(QStringLiteral("python3"));
    const QString script = QStringLiteral(GUSU_SOURCE_DIR) + QStringLiteral("/tests/fake_dap_adapter.py");
    if (python.isEmpty() || !QFileInfo::exists(script))
    {
        QTextStream { stdout } << "skip: python3 or the fake adapter is unavailable\n";
        return 77;
    }

    SuDebugAdapterConfig adapter;
    adapter.program = python;
    adapter.arguments = { script };

    SuDapClient client;
    SuDebugSession session { &client };

    bool adapterStarted = false;
    bool stopped = false;
    bool threadsChanged = false;
    bool framesChanged = false;
    bool scopesChanged = false;
    bool variablesLoaded = false;
    bool continued = false;
    QStringList errors;
    QObject::connect(&client, &SuDapClient::adapterStarted, &client, [&adapterStarted]()
    {
        adapterStarted = true;
    });
    QObject::connect(&session, &SuDebugSession::stopped, &session, [&stopped](const QString&)
    {
        stopped = true;
    });
    QObject::connect(&session, &SuDebugSession::threadsChanged, &session, [&threadsChanged]()
    {
        threadsChanged = true;
    });
    QObject::connect(&session, &SuDebugSession::framesChanged, &session, [&framesChanged](int)
    {
        framesChanged = true;
    });
    QObject::connect(&session, &SuDebugSession::scopesChanged, &session, [&scopesChanged]()
    {
        scopesChanged = true;
    });
    QObject::connect(&session, &SuDebugSession::variablesLoaded, &session,
                     [&variablesLoaded](int, const QList<SuDebugVariable>&)
    {
        variablesLoaded = true;
    });
    QObject::connect(&session, &SuDebugSession::continued, &session, [&continued]()
    {
        continued = true;
    });
    QObject::connect(&session, &SuDebugSession::errorOccurred, &session, [&errors](const QString& message)
    {
        errors.append(message);
    });

    check(client.start(adapter), QStringLiteral("the adapter starts"));
    check(waitFor(
              [&adapterStarted]()
    {
        return adapterStarted;
    }),
          QStringLiteral("adapterStarted is emitted"));
    client.setDeferConfiguration(false);
    SuDebugLaunchRequest request;
    request.mode = SuDebugLaunchRequest::Mode::Launch;
    request.program = QStringLiteral("/bin/true");
    client.startSession(request);

    check(waitFor(
              [&]()
    {
        return stopped && threadsChanged && framesChanged && scopesChanged && !session.frames().isEmpty() &&
               !session.scopes().isEmpty();
    }),
          QStringLiteral("stopped fills threads, frames and scopes"));
    check(session.isStopped(), QStringLiteral("the session is stopped"));
    check(session.threads().size() == 2 && session.threads().first().name == QStringLiteral("main") &&
              session.threads().at(1).name == QStringLiteral("worker"),
          QStringLiteral("the thread list is parsed"));
    check(session.currentThreadId() == 1, QStringLiteral("the stopped thread is selected"));
    check(session.frames().size() == 1 && session.frames().first().name == QStringLiteral("main") &&
              session.frames().first().path == QStringLiteral("/tmp/fake.cpp") && session.frames().first().line == 3,
          QStringLiteral("the stack frame is parsed"));
    check(session.currentFrameId() == 100, QStringLiteral("the top frame is selected"));
    check(session.scopes().size() == 3 && session.scopes().first().name == QStringLiteral("Locals") &&
              session.scopes().first().presentationHint == QStringLiteral("locals") &&
              session.scopes().first().variablesReference == 1000 && !session.scopes().first().registers,
          QStringLiteral("the local scope and its presentation hint are parsed"));
    check(session.scopes().at(1).name == QStringLiteral("Registers") &&
              session.scopes().at(1).presentationHint == QStringLiteral("registers") &&
              session.scopes().at(1).variablesReference == 2000 && session.scopes().at(1).registers,
          QStringLiteral("the register scope is marked as such"));
    check(session.scopes().at(2).name == QStringLiteral("Globals") &&
              session.scopes().at(2).presentationHint == QStringLiteral("globals") &&
              !session.scopes().at(2).registers,
          QStringLiteral("the global scope keeps its hint for the Variables view to filter"));

    session.requestVariables(1000);
    check(waitFor(
              [&variablesLoaded]()
    {
        return variablesLoaded;
    }),
          QStringLiteral("variables load lazily"));
    const QList<SuDebugVariable> variables = session.variables(1000);
    check(variables.size() == 4 && variables.first().name == QStringLiteral("i") &&
              variables.first().value == QStringLiteral("0"),
          QStringLiteral("the local value is parsed"));
    check(variables.at(1).name == QStringLiteral("obj") && variables.at(1).variablesReference == 1001,
          QStringLiteral("an expandable variable keeps its reference"));
    check(variables.at(2).name == QStringLiteral("ref") && variables.at(2).type == QStringLiteral("Fake &") &&
              variables.at(2).variablesReference == 1002,
          QStringLiteral("the reference variable is parsed"));
    check(variables.at(3).name == QStringLiteral("ptr") && variables.at(3).type == QStringLiteral("Fake * const") &&
              variables.at(3).variablesReference == 1004,
          QStringLiteral("the const-qualified pointer variable is parsed"));
    check(SuDebugSession::isPointerType(QStringLiteral("Fake * const")) &&
              SuDebugSession::isPointerType(QStringLiteral("Fake *")) &&
              !SuDebugSession::isPointerType(QStringLiteral("Fake &")) &&
              SuDebugSession::isIndirectType(QStringLiteral("Fake &")),
          QStringLiteral("pointer and reference types are recognized through qualifiers"));
    check(SuDebugSession::targetType(QStringLiteral("Fake * const")) == QStringLiteral("Fake") &&
              SuDebugSession::targetType(QStringLiteral("const Fake &")) == QStringLiteral("const Fake") &&
              SuDebugSession::targetType(QStringLiteral("int")) == QStringLiteral("int"),
          QStringLiteral("the displayed target type drops the pointer/reference declarator"));
    check(session.hasVariables(1000), QStringLiteral("the variables are cached"));

    // GDB DAP wraps a reference in a single child named "value". The session unwraps it so the
    // Variables view shows the referenced object's fields directly.
    session.requestVariables(1002);
    check(waitFor(
              [&session]()
    {
        return session.hasVariables(1002);
    }),
          QStringLiteral("the referenced object's variables load"));
    check(session.variables(1002).size() == 1 && session.variables(1002).first().name == QStringLiteral("member"),
          QStringLiteral("a reference's synthetic value wrapper is collapsed"));

    // The same wrapper on a pointer is collapsed too, so `*this`/`*ptr` expands to the fields.
    session.requestVariables(1004);
    check(waitFor(
              [&session]()
    {
        return session.hasVariables(1004);
    }),
          QStringLiteral("the pointer target's variables load"));
    check(session.variables(1004).size() == 1 && session.variables(1004).first().name == QStringLiteral("member"),
          QStringLiteral("a pointer's synthetic value wrapper is collapsed"));
    check(session.dereferencedVariable(1004).name == QStringLiteral("value") &&
              session.dereferencedVariable(1004).type == QStringLiteral("Fake"),
          QStringLiteral("the pointer's value-layer metadata is kept for the row"));

    // Frames are cached per thread: expanding another thread must not replace the selected one.
    bool workerFramesChanged = false;
    QObject::connect(&session, &SuDebugSession::framesChanged, &session, [&workerFramesChanged](int threadId)
    {
        if (threadId == 2)
        {
            workerFramesChanged = true;
        }
    });
    session.requestFrames(2);
    check(waitFor(
              [&workerFramesChanged]()
    {
        return workerFramesChanged;
    }),
          QStringLiteral("a non-selected thread's stack is fetched"));
    check(session.framesForThread(2).size() == 2 && session.framesForThread(2).first().name == QStringLiteral("worker"),
          QStringLiteral("the worker stack is parsed"));
    check(session.currentThreadId() == 1 && session.frames().size() == 1,
          QStringLiteral("the selected thread keeps its own frames"));

    session.selectFrame(200);
    check(waitFor(
              [&]()
    {
        return session.scopes().size() == 3 && session.currentFrameId() == 200;
    }),
          QStringLiteral("selecting a frame of another thread fetches its scopes"));
    check(session.currentThreadId() == 2, QStringLiteral("the frame's thread becomes current"));

    bool evaluated = false;
    QString evaluationResult;
    QString evaluationType;
    QString evaluationError;
    QObject::connect(&session, &SuDebugSession::evaluated, &session,
                     [&](const QString&, const QString& result, const QString& type, const QString& error)
    {
        evaluated = true;
        evaluationResult = result;
        evaluationType = type;
        evaluationError = error;
    });
    session.evaluate(QStringLiteral("1+1"));
    check(waitFor(
              [&evaluated]()
    {
        return evaluated;
    }),
          QStringLiteral("evaluate returns a result"));
    check(evaluationResult == QStringLiteral("2") && evaluationType == QStringLiteral("int") &&
              evaluationError.isEmpty(),
          QStringLiteral("the evaluation result and type are parsed"));

    check(session.stepOver(), QStringLiteral("step over is sent"));
    check(session.resume(), QStringLiteral("continue is sent"));
    check(waitFor(
              [&continued]()
    {
        return continued;
    }),
          QStringLiteral("the continued event is forwarded"));
    check(!session.isStopped() && session.threads().isEmpty() && session.frames().isEmpty() &&
              session.framesForThread(2).isEmpty(),
          QStringLiteral("continuing invalidates the stopped state"));
    check(errors.isEmpty(), QStringLiteral("no protocol errors: %1").arg(errors.join(QStringLiteral(" | "))));

    client.stop();
    waitFor([&client]()
    {
        return client.state() == SuDapClient::State::Terminated;
    });

    if (failures == 0)
    {
        QTextStream { stdout } << "passed\n";
    }
    return failures == 0 ? 0 : 1;
}
