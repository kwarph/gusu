// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuGitCommand.h"

#include <QTimer>

QT_BEGIN_NAMESPACE

SuGitCommand::SuGitCommand(QObject* parent) :
    QObject { parent }, mTimeout { new QTimer { this } }
{
    qRegisterMetaType<SuGitCommand::Result>("SuGitCommand::Result");
    mTimeout->setSingleShot(true);
    QObject::connect(mTimeout, &QTimer::timeout, this, [this]()
    {
        if (!mRunning || mDelivered)
        {
            return;
        }

        mTimedOut = true;
        if (mRunner)
        {
            mRunner->kill();
        }
    });
}

SuGitCommand::~SuGitCommand()
{
    // A runner may deliver its finish callback while the QObject children are being destroyed.
    // Refuse to emit after this point instead of touching already-destroyed members.
    mShuttingDown = true;
    if (mRunner && mRunner->isRunning())
    {
        mRunner->kill();
    }
}

bool SuGitCommand::start(const Request& request)
{
    if (mRunning)
    {
        return false;
    }

    mStandardOutput.clear();
    mStandardError.clear();
    mMaxOutputBytes = request.maxOutputBytes;
    mRunning = true;
    mDelivered = false;
    mCanceled = false;
    mTimedOut = false;
    mTruncated = false;

    SuProcessRunner::Command command;
    command.program = request.executable;
    command.arguments = request.arguments;
    command.workingDirectory = request.workingDirectory;
    command.processLabel = request.processLabel;
    command.processKind = request.processKind;
    command.originWindowId = request.originWindowId;
    command.environment = baseEnvironment();
    for (auto it = request.environment.cbegin(); it != request.environment.cend(); ++it)
    {
        command.environment.insert(it.key(), it.value());
    }

    mRunner = new SuProcessRunner { this };
    QString error;
    const bool accepted = mRunner->start(command,
                                         [this](SuProcessRunner::Channel channel, const QByteArray& data)
    {
        appendOutput(channel == SuProcessRunner::Channel::Stderr, data);
    }, [this](const SuProcessRunner::Result& result)
    {
        finish(result);
    }, &error);

    if (!accepted)
    {
        // Same asynchronous completion path as a process that fails to start.
        Result result;
        result.status = SuProcessRunner::Status::FailedToStart;
        result.error = error;
        QTimer::singleShot(0, this, [this, result]()
        {
            deliver(result);
        });
        return true;
    }

    if (request.timeoutMs > 0)
    {
        mTimeout->start(request.timeoutMs);
    }
    return true;
}

void SuGitCommand::cancel()
{
    if (!mRunning || mDelivered)
    {
        return;
    }

    mCanceled = true;
    mTimeout->stop();
    if (mRunner)
    {
        mRunner->kill();
    }
}

bool SuGitCommand::isRunning() const
{
    return mRunning && !mDelivered;
}

QMap<QString, QString> SuGitCommand::baseEnvironment()
{
    QMap<QString, QString> environment;
    environment.insert(QStringLiteral("LC_ALL"), QStringLiteral("C"));
    environment.insert(QStringLiteral("LANG"), QStringLiteral("C"));
    environment.insert(QStringLiteral("GIT_TERMINAL_PROMPT"), QStringLiteral("0"));
    environment.insert(QStringLiteral("GCM_INTERACTIVE"), QStringLiteral("never"));
    environment.insert(QStringLiteral("GIT_PAGER"), QStringLiteral("cat"));
    environment.insert(QStringLiteral("GIT_OPTIONAL_LOCKS"), QStringLiteral("0"));
    return environment;
}

void SuGitCommand::appendOutput(bool standardError, const QByteArray& data)
{
    if (data.isEmpty())
    {
        return;
    }

    emit output(data);

    QByteArray* buffer = standardError ? &mStandardError : &mStandardOutput;
    qsizetype limit = mMaxOutputBytes;
    if (standardError)
    {
        // Diagnostics never need the full status budget.
        constexpr qsizetype DiagnosticsLimit = 256 * 1024;
        limit = mMaxOutputBytes > 0 ? qMin(mMaxOutputBytes, DiagnosticsLimit) : DiagnosticsLimit;
    }

    if (limit <= 0)
    {
        buffer->append(data);
        return;
    }

    if (buffer->size() >= limit)
    {
        mTruncated = true;
        return;
    }

    const qsizetype room = limit - buffer->size();
    if (data.size() > room)
    {
        buffer->append(data.constData(), room);
        mTruncated = true;
    }
    else
    {
        buffer->append(data);
    }
}

void SuGitCommand::finish(const SuProcessRunner::Result& runnerResult)
{
    if (mShuttingDown || mDelivered)
    {
        return;
    }

    mTimeout->stop();

    Result result;
    result.exitCode = runnerResult.exitCode;
    result.status = runnerResult.status;
    result.standardOutput = mStandardOutput;
    result.standardError = mStandardError;
    if (result.status == SuProcessRunner::Status::FailedToStart && result.error.isEmpty())
    {
        result.error = tr("The process failed to start.");
    }
    deliver(result);
}

void SuGitCommand::deliver(const Result& result)
{
    if (mShuttingDown || mDelivered)
    {
        return;
    }

    mDelivered = true;
    mRunning = false;
    mTimeout->stop();

    Result finalResult = result;
    finalResult.canceled = mCanceled;
    finalResult.timedOut = mTimedOut;
    finalResult.truncated = finalResult.truncated || mTruncated;

    if (mRunner)
    {
        mRunner->deleteLater();
        mRunner = nullptr;
    }

    emit finished(finalResult);
}

QT_END_NAMESPACE
