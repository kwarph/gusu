// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"
#include "SuProcessRegistry.h"

#include <QByteArray>
#include <QMap>
#include <QObject>
#include <QString>
#include <QStringList>

#include <functional>

QT_BEGIN_NAMESPACE

class QProcess;

/**
 * @class SuProcessRunner
 * @brief One external command with separate stdout/stderr, cancellation and process-tree
 *        termination, shared by Build and Run.
 *
 * @details The runner owns exactly one QProcess at a time and is deliberately independent from
 * build-system and run semantics. Callers map the neutral Channel/Status values to their own
 * contracts. `terminate()` keeps the old build behavior (graceful request, one-second wait,
 * then kill) while `requestTerminate()` is the non-blocking path used by Run: it requests
 * termination and kills the process after the caller's grace period.
 *
 * On Unix the child starts in its own session/process group, so graceful and forced
 * termination reach helper processes. Windows currently terminates the direct child only;
 * a Job Object is the remaining hardening item.
 */
class GUSU_EXPORT SuProcessRunner : public QObject
{
    Q_OBJECT
public:
    enum class Channel
    {
        Stdout,
        Stderr
    };

    enum class Status
    {
        Normal,
        Crash,
        FailedToStart
    };

    struct Command
    {
        QString program;
        QStringList arguments;
        QString workingDirectory;
        QMap<QString, QString> environment;
        /// Keeps stdin as a writable pipe instead of /dev/null; used by request/response
        /// protocols such as DAP and by Run.
        bool stdinOpen { false };

        /// When non-empty, the started process is registered in SuProcessRegistry with this
        /// label. Short helper commands leave it empty.
        QString processLabel;
        SuProcessKind processKind { SuProcessKind::Other };
        QString originWindowId;
    };

    struct Result
    {
        int exitCode { -1 };
        Status status { Status::FailedToStart };
        bool canceled { false };
    };

    using OutputCallback = std::function<void(Channel, const QByteArray&)>;
    using FinishedCallback = std::function<void(const Result&)>;

    explicit SuProcessRunner(QObject* parent = nullptr);
    ~SuProcessRunner() override;

    /// Starts @p command. The returned false is a synchronous setup error, not a process exit.
    bool start(const Command& command, OutputCallback output, FinishedCallback finished, QString* error = nullptr);

    /// Requests graceful termination and kills after @p graceMs without blocking the caller.
    void requestTerminate(int graceMs = 3000);

    /// Requests graceful termination and waits up to one second before killing (build path).
    void terminate();

    /// Kills the process tree immediately; callers that need to wait use waitForFinished().
    void kill();

    /// Waits for the current process; true when it is already gone or finished in time.
    bool waitForFinished(int timeoutMs = 30000);

    bool isRunning() const;

    /// Writes to the child's stdin. Only meaningful when the command set stdinOpen; returns
    /// false when no process is running or the pipe is closed.
    bool write(const QByteArray& data, QString* error = nullptr);

signals:
    /// The process was actually started. A process that fails to start never emits this.
    void started();

private:
    void readOutput();
    void sendTermination(bool force);
    void cleanup();
    void deliverFinished(int exitCode, Status status);

    QProcess* mProcess { nullptr };
    OutputCallback mOutput;
    FinishedCallback mFinished;
    bool mCanceled { false };
    bool mResultDelivered { false };
    quint64 mGeneration { 0 };
    QString mRegistryId;
};

QT_END_NAMESPACE
