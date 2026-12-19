// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuDebugTypes.h"
#include "SuGlobal.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QObject>
#include <QString>

#include <functional>

QT_BEGIN_NAMESPACE

class SuDapClientPrivate;

/**
 * @class SuDapClient
 * @brief One Debug Adapter Protocol connection over a child process's stdio.
 *
 * @details The client owns the adapter process through SuProcessRunner, frames requests and
 * responses with Content-Length headers, matches responses by `seq`, and exposes adapter events
 * as signals. It is deliberately UI-free and knows nothing about projects or files; the debug
 * service and the session model build on it.
 *
 * `start()` launches the adapter. `startSession()` then performs initialize -> initialized
 * event -> launch/attach. A caller that needs finer control can send requests itself after the
 * adapter is started and initialized.
 */
class GUSU_EXPORT SuDapClient : public QObject
{
    Q_OBJECT
public:
    enum class State
    {
        Stopped,
        Starting,
        Initializing,
        Configuring,
        Running,
        Terminated,
        Failed
    };

    /// Called once per request; @p message is the adapter's error text, empty on success.
    using ResponseHandler = std::function<void(bool success, const QJsonObject& body, const QString& message)>;

    explicit SuDapClient(QObject* parent = nullptr);
    ~SuDapClient() override;

    /// Starts @p config but does not send any DAP request. False is a setup error.
    bool start(const SuDebugAdapterConfig& config, QString* error = nullptr);

    /// Sends initialize and, after the adapter's initialized event, launch/attach.
    void startSession(const SuDebugLaunchRequest& request);

    /// Sends one request; false when the adapter is not running. A null handler is allowed for
    /// fire-and-forget commands.
    bool sendRequest(const QString& command, const QJsonObject& arguments, ResponseHandler handler = {});

    /**
     * @brief Keeps the session in Configuring after launch/attach until configurationDone().
     * @details SuDebugService uses this to send the breakpoints between launch and
     * configurationDone. The default path leaves it false and sends configurationDone
     * automatically when the adapter supports it.
     */
    void setDeferConfiguration(bool defer);
    bool deferConfiguration() const;

    /// Sends one source's enabled breakpoints; an empty list clears that source.
    bool setBreakpoints(const QString& path, const QList<SuBreakpoint>& breakpoints, ResponseHandler handler = {});

    /// Replaces the function-name breakpoints (the launch uses this for main).
    bool setFunctionBreakpoints(const QStringList& functionNames, ResponseHandler handler = {});

    /// Sends configurationDone and moves a deferred session to Running on success.
    bool configurationDone(ResponseHandler handler = {});

    /// Run control. A zero threadId omits the argument, which GDB accepts for continue/step.
    bool continueExecution(int threadId = 0, ResponseHandler handler = {});
    bool pauseExecution(int threadId = 0, ResponseHandler handler = {});
    bool stepOver(int threadId = 0, ResponseHandler handler = {});
    bool stepInto(int threadId = 0, ResponseHandler handler = {});
    bool stepOut(int threadId = 0, ResponseHandler handler = {});

    /// Evaluates an expression in the REPL context; @p frameId 0 evaluates without a frame.
    bool evaluate(const QString& expression,
                  int frameId = 0,
                  const QString& context = QStringLiteral("repl"),
                  ResponseHandler handler = {});

    /**
     * @brief The DAP `evaluate` context expressions use for @p program.
     * @details DAP gives the adapter freedom in how it treats `context: "repl"`: lldb-dap
     * evaluates an expression, while GDB (and cdt-gdb-adapter) runs it as a GDB CLI command, so
     * `k+9` becomes "Undefined command: k+9". The Debugger Console asks for `"watch"` on a
     * GDB-named adapter and keeps `"repl"` elsewhere.
     */
    static QString evaluateContextForProgram(const QString& program);

    /// The context derived from the program passed to start(); `"repl"` before the adapter
    /// starts.
    QString evaluateContext() const;

    /// Sends disconnect and asks the adapter to terminate after @p graceMs.
    void stop(int graceMs = 3000);

    bool isRunning() const;
    State state() const;
    QJsonObject capabilities() const;

signals:
    void adapterStarted();
    void initialized(const QJsonObject& capabilities);

    /// Emitted after launch/attach succeeded while deferConfiguration() is true; the service
    /// should send breakpoints and then configurationDone().
    void launchAccepted();
    void sessionStarted();

    /// The adapter answered setBreakpoints; @p verified is its `breakpoints` array.
    void breakpointsSet(const QString& path, const QJsonArray& verified);
    void stopped(const QString& reason, const QJsonObject& body);
    void continued(const QJsonObject& body);
    void output(const QString& category, const QString& text);
    void terminated();
    void exited(int exitCode);

    /// The adapter process ended; @p crashed is true for a non-normal exit.
    void sessionEnded(int exitCode, bool crashed);

    /// A protocol, adapter-start or adapter-exit error. The session is no longer usable.
    void errorOccurred(const QString& message);

private:
    SuDapClientPrivate* impl;
    friend class SuDapClientPrivate;
};

QT_END_NAMESPACE
