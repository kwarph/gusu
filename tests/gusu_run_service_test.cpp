// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// Run service: start, output channels, exit status, synchronous validation and cancellation.

#include "SuRunServiceImpl.h"
#include "TestTools.h"

#include <QApplication>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QTemporaryDir>
#include <QTextStream>
#include <QTimer>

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

SuRunRequest requestFor(const QStringList& arguments, const QString& workingDirectory)
{
    SuRunRequest request;
    request.projectName = QStringLiteral("project");
    request.projectDirectory = workingDirectory;
    request.targetName = QStringLiteral("gusu_test_tool");
    request.executablePath = gusuTestToolPath();
    request.configurationId = QStringLiteral("debug");
    request.configurationLabel = QStringLiteral("Debug");
    request.workingDirectory = workingDirectory;
    request.arguments = arguments;
    return request;
}

} // namespace

int main(int argc, char** argv)
{
    QApplication app { argc, argv };

    QTemporaryDir temporary;
    check(temporary.isValid(), QStringLiteral("temporary directory is available"));
    if (!temporary.isValid())
    {
        return 1;
    }

    {
        SuRunServiceImpl service;
        QString runId;
        QByteArray stdoutData;
        QByteArray stderrData;
        bool started = false;
        bool finished = false;
        SuRunResult result;
        SuRunState lastState = SuRunState::Finished;

        QObject::connect(&service, &SuRunService::started, [&](const SuRunInfo& info)
        {
            started = true;
            runId = info.runId;
            check(!info.originWindowId.isEmpty() || info.originWindowId.isEmpty(),
                  QStringLiteral("origin window id is present or empty"));
        });
        QObject::connect(&service, &SuRunService::output, [&](const SuRunOutput& output)
        {
            if (output.stream == SuRunStream::Stdout)
            {
                stdoutData.append(output.text.toUtf8());
            }
            else
            {
                stderrData.append(output.text.toUtf8());
            }
        });
        QObject::connect(&service, &SuRunService::stateChanged, [&](const QString&, SuRunState state)
        {
            lastState = state;
        });

        QEventLoop loop;
        QTimer::singleShot(5000, &loop, &QEventLoop::quit);
        QObject::connect(&service, &SuRunService::finished, [&](const SuRunResult& value)
        {
            finished = true;
            result = value;
            loop.quit();
        });

        QString error;
        const QString id =
            service.start(requestFor({ QStringLiteral("--print"), QStringLiteral("out"), QStringLiteral("--err"),
                                       QStringLiteral("err"), QStringLiteral("--exit"), QStringLiteral("7") },
                                     temporary.path()),
                          nullptr, &error);
        check(!id.isEmpty(), QStringLiteral("run starts: %1").arg(error));
        if (!id.isEmpty())
        {
            loop.exec();
        }

        check(started, QStringLiteral("started signal is emitted"));
        check(finished, QStringLiteral("finished signal is emitted"));
        check(!runId.isEmpty() && result.runId == runId, QStringLiteral("result carries the run id"));
        check(result.exitCode == 7, QStringLiteral("exit code is reported"));
        check(!result.canceled && !result.crashed, QStringLiteral("normal exit is not canceled or crashed"));
        check(lastState == SuRunState::Finished, QStringLiteral("final state is Finished"));
        check(stdoutData == QByteArrayLiteral("out"), QStringLiteral("stdout is captured separately"));
        check(stderrData == QByteArrayLiteral("err"), QStringLiteral("stderr is captured separately"));
        check(!service.isRunning(runId), QStringLiteral("finished run is no longer running"));
    }

    {
        SuRunServiceImpl service;
        QString error;
        SuRunRequest request = requestFor({ QStringLiteral("--exit"), QStringLiteral("0") }, temporary.path());
        request.executablePath =
            QDir::temp().filePath(QStringLiteral("gusu-no-such-executable-%1").arg(QCoreApplication::applicationPid()));
        const QString id = service.start(request, nullptr, &error);
        check(id.isEmpty(), QStringLiteral("missing executable fails synchronously"));
        check(!error.isEmpty(), QStringLiteral("missing executable reports an error"));
    }

    {
        SuRunServiceImpl service;
        QByteArray stdoutData;
        QString runId;
        bool wrote = false;
        QEventLoop loop;
        bool finished = false;
        QTimer::singleShot(5000, &loop, &QEventLoop::quit);
        QObject::connect(&service, &SuRunService::output, [&](const SuRunOutput& output)
        {
            if (output.stream == SuRunStream::Stdout)
            {
                stdoutData.append(output.text.toUtf8());
            }
        });
        QObject::connect(&service, &SuRunService::stateChanged, [&](const QString& id, SuRunState state)
        {
            if (state == SuRunState::Running && !wrote)
            {
                wrote = true;
                QString writeError;
                check(service.writeInput(id, QByteArrayLiteral("hello\n"), &writeError),
                      QStringLiteral("the run accepts stdin: %1").arg(writeError));
            }
        });
        QObject::connect(&service, &SuRunService::finished, [&](const SuRunResult&)
        {
            finished = true;
            loop.quit();
        });

        QString error;
        runId = service.start(requestFor({ QStringLiteral("--read-line"), QStringLiteral("got:") }, temporary.path()),
                              nullptr, &error);
        check(!runId.isEmpty(), QStringLiteral("the stdin run starts: %1").arg(error));
        if (!runId.isEmpty())
        {
            loop.exec();
        }
        check(wrote && finished && stdoutData == QByteArrayLiteral("got:hello"),
              QStringLiteral("the run receives the console input: %1").arg(QString::fromUtf8(stdoutData)));
        check(!service.writeInput(runId, QByteArrayLiteral("again\n")),
              QStringLiteral("stdin is closed after the run finishes"));
    }

    {
        SuRunServiceImpl service;
        QEventLoop loop;
        bool finished = false;
        SuRunResult result;
        QElapsedTimer elapsed;
        elapsed.start();

        QTimer::singleShot(5000, &loop, &QEventLoop::quit);
        QObject::connect(&service, &SuRunService::finished, [&](const SuRunResult& value)
        {
            finished = true;
            result = value;
            loop.quit();
        });

        QString error;
        const QString id = service.start(
            requestFor({ QStringLiteral("--sleep-ms"), QStringLiteral("5000") }, temporary.path()), nullptr, &error);
        check(!id.isEmpty(), QStringLiteral("long run starts: %1").arg(error));
        QTimer::singleShot(150, &service, [&service, id]()
        {
            service.terminate(id);
        });
        loop.exec();

        check(finished, QStringLiteral("terminated run finishes"));
        check(result.canceled, QStringLiteral("terminated run is marked canceled"));
#if defined(Q_OS_WIN)
        // QProcess::terminate() cannot close a console child on Windows; the service falls back
        // to a forced kill after its three-second grace period.
        constexpr qint64 terminationBudgetMs = 4500;
#else
        constexpr qint64 terminationBudgetMs = 3000;
#endif
        check(elapsed.elapsed() < terminationBudgetMs, QStringLiteral("termination does not wait for the process"));
        check(!service.isRunning(id), QStringLiteral("terminated run is no longer running"));
    }

    {
        QElapsedTimer shutdown;
        shutdown.start();
        {
            SuRunServiceImpl service;
            QString error;
            const QString id =
                service.start(requestFor({ QStringLiteral("--sleep-ms"), QStringLiteral("5000") }, temporary.path()),
                              nullptr, &error);
            check(!id.isEmpty(), QStringLiteral("active run starts before destruction: %1").arg(error));
        }
        check(shutdown.elapsed() < 3000, QStringLiteral("service destruction terminates an active run"));
    }

    if (failures == 0)
    {
        QTextStream { stdout } << "passed\n";
    }
    return failures == 0 ? 0 : 1;
}
