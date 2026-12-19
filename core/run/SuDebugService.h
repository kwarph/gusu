// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuDebugTypes.h"
#include "SuGlobal.h"

#include <QObject>
#include <QString>

QT_BEGIN_NAMESPACE

class QWidget;
class SuBreakpointManager;
class SuDebugSession;
class SuDebugServicePrivate;

/**
 * @class SuDebugService
 * @brief Application-level debug sessions and the workspace breakpoint owner.
 *
 * @details The contract is a QObject because the UI and the editor gutter subscribe to its
 * asynchronous session events. `gsdebugservice` registers one Eager implementation and owns the
 * SuDapClient; consumers never start an adapter themselves. One session is active at a time;
 * the API carries the origin widget so the session can be associated with its window.
 *
 * Output is category-tagged (DAP's `output.category`): the Debugger Console shows the debugger's
 * own messages, while `stdout`/`stderr` are the debuggee's and are routed to the Run console
 * page by the Run console host. The adapter process's own stderr uses the private `adapter`
 * category so it cannot be mistaken for the debuggee's.
 */
class GUSU_EXPORT SuDebugService : public QObject
{
    Q_OBJECT
public:
    explicit SuDebugService(QObject* parent = nullptr);
    ~SuDebugService() override;

    /// The workspace breakpoint list; never null for a registered implementation.
    virtual SuBreakpointManager* breakpoints() const = 0;

    /// The active session's thread/stack/variable state, or nullptr when no session exists.
    virtual SuDebugSession* session() const = 0;

    /// Starts a local launch/attach session. False means the request was rejected
    /// synchronously; asynchronous adapter failures arrive through errorOccurred().
    virtual bool startSession(QWidget* origin, const SuDebugLaunchRequest& request) = 0;

    /// Stops the active session; a no-op when nothing is running.
    virtual void stopSession() = 0;

    virtual bool isActive() const = 0;

    /// The window id the active session was started from; empty when no session exists.
    virtual QString originWindowId() const = 0;

    /// The request of the active (or most recent) session, for relaunch and the Run console page.
    virtual SuDebugLaunchRequest lastRequest() const = 0;

    /**
     * @brief Starts lastRequest() again.
     * @details When a session is already active it is stopped first and the new one starts once
     * the adapter has ended, so the Debug view's Relaunch works in both states. A session that
     * was never started, or whose last request was an attach, is refused.
     */
    virtual bool relaunch(QWidget* origin) = 0;

signals:
    /// Emitted after the adapter process is accepted, before sessionStarted(); an adapter such
    /// as lldb-dap can spend several seconds loading symbols before the first stop. The Debug
    /// view shows its starting state from this signal.
    void sessionStarting();
    void sessionStarted();
    void sessionEnded();
    void activeChanged(bool active);

    /// @p category is the DAP output category: `console`, `stdout`, `stderr`, `telemetry`, or
    /// `adapter` for the adapter process's own stderr.
    void output(const QString& category, const QString& text);

    void stopped(const QString& reason);
    void continued();
    void errorOccurred(const QString& message);
};

QT_END_NAMESPACE
