// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// SuGitCommand: the SuProcessRunner wrapper's environment, caps, timeout and cancellation.

#include "SuGitCommand.h"

#include "SuProcessRegistry.h"

#include <QByteArray>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFileInfo>
#include <QString>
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

struct Run
{
    SuGitCommand::Result result;
    bool finished { false };
    qint64 elapsedMs { 0 };
};

Run runCommand(const SuGitCommand::Request& request, int cancelAfterMs = -1)
{
    SuGitCommand command;
    Run run;
    QEventLoop loop;

    QObject::connect(&command, &SuGitCommand::finished, &loop, [&run, &loop](const SuGitCommand::Result& result)
    {
        run.result = result;
        run.finished = true;
        loop.quit();
    });
    QTimer::singleShot(10000, &loop, &QEventLoop::quit);

    QElapsedTimer elapsed;
    elapsed.start();
    const bool started = command.start(request);
    check(started, QStringLiteral("the command request is accepted"));
    if (cancelAfterMs >= 0)
    {
        QTimer::singleShot(cancelAfterMs, &command, &SuGitCommand::cancel);
    }

    loop.exec();
    run.elapsedMs = elapsed.elapsed();
    check(run.finished, QStringLiteral("the command reports completion"));
    return run;
}

QString shellPath()
{
    const QString shell = QStringLiteral("/bin/sh");
    return QFileInfo::exists(shell) ? shell : QString();
}

void successfulCommand()
{
    SuGitCommand::Request request;
    request.executable = shellPath();
    request.arguments = { QStringLiteral("-c"), QStringLiteral("printf 'hello'") };
    request.timeoutMs = 2000;

    const Run run = runCommand(request);
    check(run.result.status == SuProcessRunner::Status::Normal, QStringLiteral("a normal command exits normally"));
    check(run.result.exitCode == 0, QStringLiteral("a successful command exits 0"));
    check(run.result.standardOutput == QByteArray("hello"), QStringLiteral("stdout is captured"));
    check(!run.result.truncated && !run.result.timedOut && !run.result.canceled,
          QStringLiteral("a normal command is neither truncated, timed out nor canceled"));
}

void stderrAndExitCode()
{
    SuGitCommand::Request request;
    request.executable = shellPath();
    request.arguments = { QStringLiteral("-c"), QStringLiteral("printf 'oops' >&2; exit 3") };
    request.timeoutMs = 2000;

    const Run run = runCommand(request);
    check(run.result.status == SuProcessRunner::Status::Normal, QStringLiteral("a non-zero exit is still Normal"));
    check(run.result.exitCode == 3, QStringLiteral("the exit code is preserved"));
    check(run.result.standardError == QByteArray("oops"), QStringLiteral("stderr is captured"));
}

void environment()
{
    SuGitCommand::Request request;
    request.executable = shellPath();
    request.arguments = { QStringLiteral("-c"), QStringLiteral("printf '%s|%s' \"$LC_ALL\" \"$GIT_TERMINAL_PROMPT\"") };
    request.timeoutMs = 2000;

    const Run run = runCommand(request);
    check(run.result.standardOutput == QByteArray("C|0"), QStringLiteral("the base Git environment is applied"));
}

void outputCap()
{
    SuGitCommand::Request request;
    request.executable = shellPath();
    request.arguments = { QStringLiteral("-c"), QStringLiteral("printf '0123456789'") };
    request.timeoutMs = 2000;
    request.maxOutputBytes = 4;

    const Run run = runCommand(request);
    check(run.result.standardOutput == QByteArray("0123"), QStringLiteral("stdout is capped"));
    check(run.result.truncated, QStringLiteral("a capped command is marked truncated"));
}

void streamingOutputAndProcessLabel()
{
    SuGitCommand::Request request;
    request.executable = shellPath();
    request.arguments = { QStringLiteral("-c"), QStringLiteral("printf 'first'; sleep 0.5; printf 'second'") };
    request.timeoutMs = 5000;
    request.processLabel = QStringLiteral("Test remote command");
    request.processKind = SuProcessKind::Other;

    SuGitCommand command;
    QByteArray streamed;
    bool outputWhileRunning = false;
    bool processRegistered = false;
    bool finished = false;
    QEventLoop loop;

    QObject::connect(&command, &SuGitCommand::output, &loop, [&streamed](const QByteArray& data)
    {
        streamed += data;
    });
    QObject::connect(&command, &SuGitCommand::finished, &loop, [&finished, &loop](const SuGitCommand::Result&)
    {
        finished = true;
        loop.quit();
    });

    QTimer poll;
    poll.setInterval(10);
    QObject::connect(&poll, &QTimer::timeout, &loop, [&]()
    {
        if (!finished && streamed.contains("first"))
        {
            outputWhileRunning = true;
        }
        for (const SuProcessInfo& process : SuProcessRegistry::instance()->processes())
        {
            if (process.label == request.processLabel)
            {
                processRegistered = true;
            }
        }
    });
    poll.start();
    QTimer::singleShot(6000, &loop, &QEventLoop::quit);

    check(command.start(request), QStringLiteral("the streaming command is accepted"));
    loop.exec();
    poll.stop();

    check(streamed == QByteArray("firstsecond"), QStringLiteral("output chunks reach the streaming signal"));
    check(outputWhileRunning, QStringLiteral("output is delivered before the command finishes"));
    check(processRegistered, QStringLiteral("a labeled command is registered in the Processes registry"));
}

void missingExecutable()
{
    SuGitCommand::Request request;
    request.executable = QStringLiteral("/definitely/not/a/git");
    request.timeoutMs = 2000;

    const Run run = runCommand(request);
    check(run.result.status == SuProcessRunner::Status::FailedToStart,
          QStringLiteral("a missing executable fails to start"));
    check(!run.result.error.isEmpty(), QStringLiteral("a failed start carries an error"));
}

void timeout()
{
    SuGitCommand::Request request;
    request.executable = shellPath();
    request.arguments = { QStringLiteral("-c"), QStringLiteral("sleep 5") };
    request.timeoutMs = 150;

    const Run run = runCommand(request);
    check(run.result.timedOut, QStringLiteral("a timeout is reported"));
    check(!run.result.canceled, QStringLiteral("a timeout is not a user cancellation"));
    check(run.elapsedMs < 3000, QStringLiteral("a timeout kills the process promptly"));
}

void cancellation()
{
    SuGitCommand::Request request;
    request.executable = shellPath();
    request.arguments = { QStringLiteral("-c"), QStringLiteral("sleep 5") };
    request.timeoutMs = 5000;

    const Run run = runCommand(request, 100);
    check(run.result.canceled, QStringLiteral("a user cancellation is reported"));
    check(!run.result.timedOut, QStringLiteral("a user cancellation is not a timeout"));
    check(run.elapsedMs < 3000, QStringLiteral("cancellation kills the process promptly"));
}

void secondStartIsRefused()
{
    SuGitCommand command;
    SuGitCommand::Request request;
    request.executable = shellPath();
    request.arguments = { QStringLiteral("-c"), QStringLiteral("sleep 5") };
    request.timeoutMs = 5000;

    bool finished = false;
    QEventLoop loop;
    QObject::connect(&command, &SuGitCommand::finished, &loop, [&finished, &loop]()
    {
        finished = true;
        loop.quit();
    });
    QTimer::singleShot(2000, &loop, &QEventLoop::quit);

    check(command.start(request), QStringLiteral("the first start is accepted"));
    check(!command.start(request), QStringLiteral("a second start while running is refused"));
    command.cancel();
    loop.exec();
    check(finished, QStringLiteral("the canceled command still finishes"));
}

} // namespace

int main(int argc, char** argv)
{
    QCoreApplication app { argc, argv };
    Q_UNUSED(app)

    if (shellPath().isEmpty())
    {
        QTextStream { stderr } << "skip: /bin/sh is unavailable\n";
        return 77;
    }

    successfulCommand();
    stderrAndExitCode();
    environment();
    outputCap();
    streamingOutputAndProcessLabel();
    missingExecutable();
    timeout();
    cancellation();
    secondStartIsRefused();

    if (failures == 0)
    {
        QTextStream { stdout } << "passed\n";
    }
    return failures == 0 ? 0 : 1;
}
