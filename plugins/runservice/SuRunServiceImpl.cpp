// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuRunServiceImpl.h"

#include "SuConsoleTypes.h"
#include "SuNamedFolders.h"
#include "SuPerspective.h"
#include "SuProblemsTypes.h"
#include "SuProcessRunner.h"
#include "SuRunViewTypes.h"
#include "SuTextEncoding.h"

#include <QcwPluginManager.h>
#include <QcwTabFolder.h>
#include <QcwView.h>
#include <QcwViewCreator.h>
#include <QcwWindow.h>

#include <QApplication>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QUuid>

QT_BEGIN_NAMESPACE

namespace
{

QcwWindow* windowForOrigin(QWidget* origin)
{
    if (auto* view = qobject_cast<QcwView*>(origin))
    {
        if (auto* window = view->owningWindow())
        {
            return window;
        }
    }
    if (origin)
    {
        if (auto* window = qobject_cast<QcwWindow*>(origin->window()))
        {
            return window;
        }
    }
    return qobject_cast<QcwWindow*>(QApplication::activeWindow());
}

QcwTabFolder* placementFolder(QcwWindow* window)
{
    if (!window)
    {
        return nullptr;
    }
    if (auto* perspective = qobject_cast<SuPerspective*>(window->currentPerspective()))
    {
        if (auto* folder = perspective->getFolder(SuNamedFolders::Bottom))
        {
            return folder;
        }
        if (auto* folder = perspective->folderOfViewType(SuProblemsTypes::Problems))
        {
            return folder;
        }
        if (auto* folder = perspective->folderOfViewType(SuConsoleTypes::BuildConsole))
        {
            return folder;
        }
    }
    return window->sharedFolder();
}

} // namespace

class SuRunServiceImplPrivate
{
public:
    struct Job
    {
        QString runId;
        QString originWindowId;
        SuRunRequest request;
        SuProcessRunner* runner { nullptr };
        SuRunState state { SuRunState::Starting };
        QElapsedTimer timer;
        qint64 sequence { 0 };
        bool canceled { false };
        bool finished { false };
        SuTextStreamDecoder stdoutDecoder { SuTextEncoding::toolEncoding() };
        SuTextStreamDecoder stderrDecoder { SuTextEncoding::toolEncoding() };
    };

    explicit SuRunServiceImplPrivate(SuRunServiceImpl* interface) :
        owner { interface }
    {
    }

    SuRunServiceImpl* owner { nullptr };
    QHash<QString, Job*> jobs;

    void emitState(Job* job, SuRunState state)
    {
        if (!job || job->finished)
        {
            return;
        }
        job->state = state;
        emit owner->stateChanged(job->runId, state);
    }

    void finish(Job* job, const SuProcessRunner::Result& processResult)
    {
        if (!job || job->finished)
        {
            return;
        }
        job->finished = true;

        SuRunResult result;
        result.runId = job->runId;
        result.projectName = job->request.projectName;
        result.executablePath = job->request.executablePath;
        result.exitCode = processResult.exitCode;
        result.canceled = processResult.canceled || job->canceled;
        result.crashed = processResult.status == SuProcessRunner::Status::Crash && !result.canceled;
        result.durationMs = job->timer.isValid() ? job->timer.elapsed() : 0;
        if (processResult.status == SuProcessRunner::Status::FailedToStart)
        {
            result.message = SuRunServiceImpl::tr("The process could not be started.");
        }
        else if (result.crashed)
        {
            result.message = SuRunServiceImpl::tr("The process crashed.");
        }

        jobs.remove(job->runId);
        if (job->runner)
        {
            job->runner->deleteLater();
        }
        delete job;

        emit owner->stateChanged(result.runId, SuRunState::Finished);
        emit owner->finished(result);
    }

    void terminateJob(Job* job, bool force)
    {
        if (!job || !job->runner)
        {
            return;
        }

        if (force)
        {
            job->runner->kill();
        }
        else
        {
            job->runner->requestTerminate(3000);
        }
    }

    void requestTermination(Job* job)
    {
        if (!job || job->finished || job->canceled)
        {
            return;
        }

        job->canceled = true;
        emitState(job, SuRunState::Stopping);
        terminateJob(job, false);
    }
};

SuRunServiceImpl::SuRunServiceImpl(QObject* parent) :
    SuRunService { parent }, impl { new SuRunServiceImplPrivate { this } }
{
}

SuRunServiceImpl::~SuRunServiceImpl()
{
    // stop() owns the terminate/wait/delete sequence and handles the finished() callbacks that
    // waitForFinished() may deliver while it runs.
    stop();
    delete impl;
}

void SuRunServiceImpl::stop()
{
    const QList<QString> ids = impl->jobs.keys();
    for (const QString& runId : ids)
    {
        if (auto* job = impl->jobs.value(runId, nullptr))
        {
            job->canceled = true;
            if (job->runner)
            {
                job->runner->kill();
                job->runner->waitForFinished(1000);
            }
        }
    }

    for (SuRunServiceImplPrivate::Job* job : impl->jobs)
    {
        if (job->runner)
        {
            job->runner->deleteLater();
        }
        delete job;
    }
    impl->jobs.clear();
}

QString SuRunServiceImpl::start(const SuRunRequest& request, QWidget* origin, QString* error)
{
    const auto fail = [error](const QString& message)
    {
        if (error)
        {
            *error = message;
        }
        return QString {};
    };

    if (request.executablePath.trimmed().isEmpty())
    {
        return fail(tr("The run request has no executable."));
    }

    const QFileInfo executable { request.executablePath };
    if (!executable.isFile() || !executable.isExecutable())
    {
        return fail(tr("The executable does not exist or is not executable: %1").arg(request.executablePath));
    }

    QString workingDirectory = request.workingDirectory;
    if (workingDirectory.isEmpty())
    {
        workingDirectory = request.projectDirectory;
    }
    if (workingDirectory.isEmpty())
    {
        workingDirectory = executable.absolutePath();
    }
    if (!QFileInfo { workingDirectory }.isDir())
    {
        return fail(tr("The working directory does not exist: %1").arg(workingDirectory));
    }

    auto* job = new SuRunServiceImplPrivate::Job;
    job->runId = QUuid::createUuid().toString(QUuid::WithoutBraces);
    job->request = request;
    job->request.workingDirectory = workingDirectory;
    job->timer.start();

    QcwWindow* window = windowForOrigin(origin);
    if (window)
    {
        job->originWindowId = window->id();

        // Ensure the host exists before started() is emitted, so the view is already listening
        // on its service connection. The provider stores no view pointer.
        QcwView* host = window->viewOfType(QString(SuRunViewTypes::RunConsoleHost));
        if (!host)
        {
            if (auto* creator = pluginManager->getPluginT<QcwViewCreator>(QString(SuRunViewTypes::RunConsoleHost)))
            {
                host = creator->create(nullptr, true);
                if (host)
                {
                    QcwTabFolder* folder = placementFolder(window);
                    if (!folder || folder->addTab(host, host->windowTitle(), creator->defaultViewIcon()) < 0)
                    {
                        delete host;
                        host = nullptr;
                    }
                }
            }
        }
        if (host)
        {
            window->revealView(host);
        }
    }

    auto* runner = new SuProcessRunner { this };
    job->runner = runner;
    impl->jobs.insert(job->runId, job);

    const QString runId = job->runId;
    QObject::connect(runner, &SuProcessRunner::started, this, [this, runId]()
    {
        auto* current = impl->jobs.value(runId, nullptr);
        if (current)
        {
            impl->emitState(current, SuRunState::Running);
        }
    });

    SuRunInfo info;
    info.runId = runId;
    info.originWindowId = job->originWindowId;
    info.projectName = request.projectName;
    info.targetName = request.targetName.isEmpty() ? executable.fileName() : request.targetName;
    info.executablePath = request.executablePath;
    info.configurationId = request.configurationId;
    info.configurationLabel = request.configurationLabel;
    info.workingDirectory = workingDirectory;
    info.arguments = request.arguments;
    info.environment = request.environment;
    info.startedAt = QDateTime::currentDateTimeUtc();

    SuProcessRunner::Command command;
    command.program = request.executablePath;
    command.arguments = request.arguments;
    command.workingDirectory = workingDirectory;
    command.environment = request.environment;
    // Interactive programs read their input from the Run console's bottom field.
    command.stdinOpen = true;
    command.processKind = SuProcessKind::Run;
    command.processLabel = tr("Run: %1").arg(info.targetName);
    command.originWindowId = job->originWindowId;

    emit started(info);
    impl->emitState(job, SuRunState::Starting);

    QString startError;
    if (!runner->start(command,
                       [this, runId](SuProcessRunner::Channel channel, const QByteArray& data)
    {
        auto* current = impl->jobs.value(runId, nullptr);
        if (!current)
        {
            return;
        }

        SuRunOutput output;
        output.runId = runId;
        output.stream = channel == SuProcessRunner::Channel::Stdout ? SuRunStream::Stdout : SuRunStream::Stderr;
        output.text = channel == SuProcessRunner::Channel::Stdout ? current->stdoutDecoder.decode(data) :
                                                                    current->stderrDecoder.decode(data);
        output.sequence = ++current->sequence;
        output.timestamp = QDateTime::currentDateTimeUtc();
        emit this->output(output);
    }, [this, runId](const SuProcessRunner::Result& processResult)
    {
        auto* current = impl->jobs.value(runId, nullptr);
        if (current)
        {
            impl->finish(current, processResult);
        }
    }, &startError))
    {
        impl->jobs.remove(runId);
        delete job;
        runner->deleteLater();
        return fail(startError);
    }

    if (error)
    {
        error->clear();
    }
    return runId;
}

void SuRunServiceImpl::terminate(const QString& runId)
{
    impl->requestTermination(impl->jobs.value(runId, nullptr));
}

void SuRunServiceImpl::terminateForWindow(QWidget* origin)
{
    QcwWindow* window = windowForOrigin(origin);
    if (!window)
    {
        return;
    }

    const QString windowId = window->id();
    const QList<QString> ids = impl->jobs.keys();
    for (const QString& runId : ids)
    {
        auto* job = impl->jobs.value(runId, nullptr);
        if (job && job->originWindowId == windowId)
        {
            impl->requestTermination(job);
        }
    }
}

bool SuRunServiceImpl::isRunning(const QString& runId) const
{
    return impl->jobs.contains(runId);
}

bool SuRunServiceImpl::writeInput(const QString& runId, const QByteArray& data, QString* error)
{
    auto* job = impl->jobs.value(runId, nullptr);
    if (!job || job->finished || !job->runner)
    {
        if (error)
        {
            *error = tr("The run is not active.");
        }
        return false;
    }
    return job->runner->write(data, error);
}

int SuRunServiceImpl::activeRunCountForWindow(QWidget* origin) const
{
    QcwWindow* window = windowForOrigin(origin);
    if (!window)
    {
        return 0;
    }

    const QString windowId = window->id();
    int count = 0;
    for (auto* job : impl->jobs)
    {
        if (job->originWindowId == windowId)
        {
            ++count;
        }
    }
    return count;
}

QT_END_NAMESPACE
