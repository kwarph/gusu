// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// The shared process runner: separate streams, exit status, failed start and cancellation.

#include "SuProcessRunner.h"
#include "TestTools.h"

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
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

} // namespace

int main(int argc, char** argv)
{
    QCoreApplication app { argc, argv };
    const QString tool = gusuTestToolPath();

    {
        SuProcessRunner runner;
        QByteArray standardOutput;
        QByteArray standardError;
        bool finished = false;
        SuProcessRunner::Result result;
        QString error;

        SuProcessRunner::Command command;
        command.program = tool;
        command.arguments = { QStringLiteral("--print"), QStringLiteral("out"),    QStringLiteral("--err"),
                              QStringLiteral("err"),     QStringLiteral("--exit"), QStringLiteral("3") };

        QEventLoop loop;
        QTimer::singleShot(5000, &loop, &QEventLoop::quit);
        const bool started = runner.start(command,
                                          [&](SuProcessRunner::Channel channel, const QByteArray& data)
        {
            (channel == SuProcessRunner::Channel::Stdout ? standardOutput : standardError).append(data);
        }, [&](const SuProcessRunner::Result& value)
        {
            finished = true;
            result = value;
            loop.quit();
        }, &error);
        check(started, QStringLiteral("runner starts the command: %1").arg(error));
        if (started)
        {
            loop.exec();
        }

        check(finished, QStringLiteral("finished callback runs"));
        check(result.exitCode == 3 && result.status == SuProcessRunner::Status::Normal,
              QStringLiteral("exit code and status are reported"));
        check(standardOutput == QByteArrayLiteral("out"), QStringLiteral("stdout is not merged with stderr"));
        check(standardError == QByteArrayLiteral("err"), QStringLiteral("stderr is captured separately"));
        check(!runner.isRunning(), QStringLiteral("runner is idle after finishing"));
    }

    {
        SuProcessRunner runner;
        bool finished = false;
        SuProcessRunner::Result result;
        QEventLoop loop;
        QElapsedTimer elapsed;
        elapsed.start();

        SuProcessRunner::Command command;
        command.program = tool;
        command.arguments = { QStringLiteral("--sleep-ms"), QStringLiteral("5000") };

        QTimer::singleShot(3000, &loop, &QEventLoop::quit);
        const bool started = runner.start(command,
                                          [](SuProcessRunner::Channel, const QByteArray&)
        {
        }, [&](const SuProcessRunner::Result& value)
        {
            finished = true;
            result = value;
            loop.quit();
        }, nullptr);
        check(started, QStringLiteral("cancellable command starts"));
        QTimer::singleShot(100, &runner, [&runner]
        {
            runner.requestTerminate(100);
        });
        if (started)
        {
            loop.exec();
        }

        check(finished, QStringLiteral("cancel finishes the command"));
        check(result.canceled, QStringLiteral("cancel is reported in the result"));
        check(elapsed.elapsed() < 3000, QStringLiteral("cancel does not wait for the command to finish"));
    }

    {
        SuProcessRunner runner;
        bool finished = false;
        SuProcessRunner::Result result;
        QEventLoop loop;
        QTimer::singleShot(5000, &loop, &QEventLoop::quit);

        SuProcessRunner::Command command;
        command.program =
            QDir::temp().filePath(QStringLiteral("gusu-no-such-executable-%1").arg(QCoreApplication::applicationPid()));
        runner.start(command,
                     [](SuProcessRunner::Channel, const QByteArray&)
        {
        }, [&](const SuProcessRunner::Result& value)
        {
            finished = true;
            result = value;
            loop.quit();
        });
        loop.exec();

        check(finished, QStringLiteral("failed start reports a result"));
        check(result.status == SuProcessRunner::Status::FailedToStart,
              QStringLiteral("failed start has the FailedToStart status"));
        check(!runner.isRunning(), QStringLiteral("failed start leaves the runner idle"));
    }

    {
        SuProcessRunner runner;
        QByteArray standardOutput;
        bool finished = false;
        QEventLoop loop;
        QTimer::singleShot(5000, &loop, &QEventLoop::quit);

        SuProcessRunner::Command command;
        command.program = tool;
        command.arguments = { QStringLiteral("--read-line"), QStringLiteral("got:") };
        command.stdinOpen = true;

        const bool started = runner.start(command,
                                          [&](SuProcessRunner::Channel channel, const QByteArray& data)
        {
            if (channel == SuProcessRunner::Channel::Stdout)
            {
                standardOutput.append(data);
            }
        }, [&](const SuProcessRunner::Result&)
        {
            finished = true;
            loop.quit();
        });
        check(started, QStringLiteral("the stdin fixture starts"));
        if (started)
        {
            QObject::connect(&runner, &SuProcessRunner::started, &runner, [&runner]()
            {
                QString error;
                check(runner.write(QByteArrayLiteral("hello\n"), &error),
                      QStringLiteral("the runner writes to the child's stdin: %1").arg(error));
            });
            loop.exec();
        }
        check(finished && standardOutput == QByteArrayLiteral("got:hello"),
              QStringLiteral("the child reads the written stdin: %1").arg(QString::fromUtf8(standardOutput)));
    }

    if (failures == 0)
    {
        QTextStream { stdout } << "passed\n";
    }
    return failures == 0 ? 0 : 1;
}
