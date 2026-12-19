// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuProcessRunner.h"

#include <QByteArray>
#include <QMap>
#include <QMetaType>
#include <QObject>
#include <QString>
#include <QStringList>

QT_BEGIN_NAMESPACE

class QTimer;

/**
 * @class SuGitCommand
 * @brief One asynchronous Git command through SuProcessRunner.
 *
 * @details The class is deliberately one-shot in practice: the provider creates one object per
 * command (or per sequential job), calls start() once and deletes it after finished(). It adds
 * the provider-wide environment, an output cap and a timeout to SuProcessRunner; it never
 * builds a shell string and never stores credentials. A failed-to-start process is reported
 * through finished() asynchronously, so callers have one completion path.
 */
class SuGitCommand : public QObject
{
    Q_OBJECT
public:
    struct Request
    {
        /// The Git executable; the provider normally leaves the default.
        QString executable { QStringLiteral("git") };
        QStringList arguments;
        QString workingDirectory;
        /// Extra environment merged over baseEnvironment(); tests use it for Git config
        /// isolation, production normally leaves it empty.
        QMap<QString, QString> environment;
        /// 0 disables the timeout.
        int timeoutMs { 10000 };
        /// Cap on stdout and on the smaller diagnostics budget; 0 means no stdout cap.
        qsizetype maxOutputBytes { 16 * 1024 * 1024 };
        /// When non-empty, the running process is visible in the Processes view and the window
        /// status bar. Long network commands set this; short helper commands leave it empty.
        QString processLabel;
        SuProcessKind processKind { SuProcessKind::Other };
        QString originWindowId;
    };

    struct Result
    {
        int exitCode { -1 };
        SuProcessRunner::Status status { SuProcessRunner::Status::FailedToStart };
        bool canceled { false };
        bool timedOut { false };
        bool truncated { false };
        QByteArray standardOutput;
        QByteArray standardError;
        /// A synchronous setup error (empty executable, runner refused to start, ...).
        QString error;
    };

    explicit SuGitCommand(QObject* parent = nullptr);
    ~SuGitCommand() override;

    /// Accepts the request and returns true. Every outcome, including a failed start, is
    /// delivered through finished(). False means this object is already running.
    bool start(const Request& request);

    /// Kills the process; finished() follows with canceled=true.
    void cancel();

    bool isRunning() const;

    /// The environment every provider command starts from. Request.environment is merged on top.
    static QMap<QString, QString> baseEnvironment();

signals:
    void finished(const SuGitCommand::Result& result);

    /// Raw output chunks as they arrive, before the completion buffers are filled. Long
    /// commands (fetch/pull/push) forward this to a console so progress is visible.
    void output(const QByteArray& data);

private:
    void appendOutput(bool standardError, const QByteArray& data);
    void finish(const SuProcessRunner::Result& result);
    void deliver(const Result& result);

    QTimer* mTimeout { nullptr };
    SuProcessRunner* mRunner { nullptr };
    QByteArray mStandardOutput;
    QByteArray mStandardError;
    qsizetype mMaxOutputBytes { 0 };
    bool mRunning { false };
    bool mDelivered { false };
    bool mCanceled { false };
    bool mTimedOut { false };
    bool mTruncated { false };
    bool mShuttingDown { false };
};

Q_DECLARE_METATYPE(SuGitCommand::Result)

QT_END_NAMESPACE
