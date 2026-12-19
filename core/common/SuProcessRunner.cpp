// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuProcessRunner.h"

#include <QProcess>
#include <QProcessEnvironment>
#include <QTimer>

#include <algorithm>

#ifdef Q_OS_UNIX
#include <csignal>
#include <unistd.h>
#endif

QT_BEGIN_NAMESPACE

SuProcessRunner::SuProcessRunner(QObject* parent) :
    QObject { parent }
{
}

SuProcessRunner::~SuProcessRunner()
{
    if (!mRegistryId.isEmpty())
    {
        SuProcessRegistry::instance()->removeProcess(mRegistryId);
        mRegistryId.clear();
    }
    if (mProcess)
    {
        kill();
        mProcess->waitForFinished(500);
    }
}

bool SuProcessRunner::start(const Command& command, OutputCallback output, FinishedCallback finished, QString* error)
{
    if (mProcess)
    {
        if (error)
        {
            *error = tr("A process is already running.");
        }
        return false;
    }

    if (command.program.trimmed().isEmpty())
    {
        if (error)
        {
            *error = tr("The command has no executable.");
        }
        return false;
    }

    mOutput = std::move(output);
    mFinished = std::move(finished);
    mCanceled = false;
    mResultDelivered = false;
    ++mGeneration;

    auto* process = new QProcess { this };
    process->setWorkingDirectory(command.workingDirectory);
    process->setProcessChannelMode(QProcess::SeparateChannels);
    if (!command.stdinOpen)
    {
        process->setStandardInputFile(QProcess::nullDevice());
    }

    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    for (auto it = command.environment.cbegin(); it != command.environment.cend(); ++it)
    {
        environment.insert(it.key(), it.value());
    }
    process->setProcessEnvironment(environment);

#ifdef Q_OS_UNIX
    process->setChildProcessModifier([]()
    {
        ::setsid();
    });
#endif

    connect(process, &QProcess::readyReadStandardOutput, this, &SuProcessRunner::readOutput);
    connect(process, &QProcess::readyReadStandardError, this, &SuProcessRunner::readOutput);
    connect(process, &QProcess::started, this, [this, command]()
    {
        if (!command.processLabel.isEmpty())
        {
            SuProcessInfo info;
            info.kind = command.processKind;
            info.label = command.processLabel;
            info.program = command.program;
            info.arguments = command.arguments;
            info.workingDirectory = command.workingDirectory;
            info.pid = mProcess ? mProcess->processId() : 0;
            info.originWindowId = command.originWindowId;
            mRegistryId = SuProcessRegistry::instance()->addProcess(info, [this](bool force)
            {
                if (force)
                {
                    kill();
                }
                else
                {
                    requestTerminate(3000);
                }
            });
        }
        emit started();
    });
    connect(process, &QProcess::finished, this, [this](int exitCode, QProcess::ExitStatus status)
    {
        readOutput();
        deliverFinished(exitCode, status == QProcess::NormalExit ? Status::Normal : Status::Crash);
    });
    connect(process, &QProcess::errorOccurred, this, [this, process](QProcess::ProcessError processError)
    {
        if (processError == QProcess::FailedToStart && mProcess == process)
        {
            deliverFinished(-1, Status::FailedToStart);
        }
    });

    mProcess = process;
    process->start(command.program, command.arguments);

    if (error)
    {
        error->clear();
    }
    return true;
}

void SuProcessRunner::requestTerminate(int graceMs)
{
    if (!mProcess || mResultDelivered)
    {
        return;
    }

    mCanceled = true;
    if (!mRegistryId.isEmpty())
    {
        SuProcessRegistry::instance()->setState(mRegistryId, SuProcessState::Stopping);
    }
    sendTermination(false);

    const quint64 generation = mGeneration;
    QTimer::singleShot(std::max(0, graceMs), this, [this, generation]()
    {
        if (generation == mGeneration && mProcess && mCanceled && !mResultDelivered &&
            mProcess->state() != QProcess::NotRunning)
        {
            sendTermination(true);
        }
    });
}

void SuProcessRunner::terminate()
{
    if (!mProcess || mResultDelivered)
    {
        return;
    }

    mCanceled = true;
    if (!mRegistryId.isEmpty())
    {
        SuProcessRegistry::instance()->setState(mRegistryId, SuProcessState::Stopping);
    }
    QProcess* process = mProcess;
    sendTermination(false);
    process->waitForFinished(1000);
    if (mProcess == process)
    {
        sendTermination(true);
    }
}

void SuProcessRunner::kill()
{
    if (!mProcess || mResultDelivered)
    {
        return;
    }

    mCanceled = true;
    if (!mRegistryId.isEmpty())
    {
        SuProcessRegistry::instance()->setState(mRegistryId, SuProcessState::Stopping);
    }
    sendTermination(true);
}

bool SuProcessRunner::waitForFinished(int timeoutMs)
{
    return mProcess ? mProcess->waitForFinished(timeoutMs) : true;
}

bool SuProcessRunner::isRunning() const
{
    return mProcess != nullptr;
}

bool SuProcessRunner::write(const QByteArray& data, QString* error)
{
    if (!mProcess || mProcess->state() != QProcess::Running)
    {
        if (error)
        {
            *error = tr("The process is not running.");
        }
        return false;
    }
    if (mProcess->write(data) != data.size())
    {
        if (error)
        {
            *error = tr("The process input pipe is closed.");
        }
        return false;
    }
    return true;
}

void SuProcessRunner::readOutput()
{
    if (!mProcess || !mOutput)
    {
        return;
    }

    const QByteArray standardOutput = mProcess->readAllStandardOutput();
    if (!standardOutput.isEmpty())
    {
        mOutput(Channel::Stdout, standardOutput);
    }

    const QByteArray standardError = mProcess->readAllStandardError();
    if (!standardError.isEmpty())
    {
        mOutput(Channel::Stderr, standardError);
    }
}

void SuProcessRunner::sendTermination(bool force)
{
    if (!mProcess)
    {
        return;
    }

#ifdef Q_OS_UNIX
    const qint64 pid = mProcess->processId();
    if (pid > 0)
    {
        const int signalNumber = force ? SIGKILL : SIGTERM;
        if (::kill(static_cast<pid_t>(-pid), signalNumber) == 0)
        {
            return;
        }
    }
#endif

    if (force)
    {
        mProcess->kill();
    }
    else
    {
        mProcess->terminate();
    }
}

void SuProcessRunner::cleanup()
{
    if (!mProcess)
    {
        return;
    }

    QProcess* process = mProcess;
    mProcess = nullptr;
    mOutput = {};
    mFinished = {};
    process->deleteLater();
}

void SuProcessRunner::deliverFinished(int exitCode, Status status)
{
    if (mResultDelivered || !mFinished)
    {
        return;
    }

    mResultDelivered = true;
    if (!mRegistryId.isEmpty())
    {
        SuProcessRegistry::instance()->removeProcess(mRegistryId);
        mRegistryId.clear();
    }
    Result result;
    result.exitCode = exitCode;
    result.status = status;
    result.canceled = mCanceled;

    const FinishedCallback finished = mFinished;
    cleanup();
    finished(result);
}

QT_END_NAMESPACE
