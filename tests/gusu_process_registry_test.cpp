// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// Process registry: active child metadata, graceful stop through the producer callback and
// automatic removal when the process finishes.

#include "SuProcessRegistry.h"
#include "SuProcessRunner.h"
#include "TestTools.h"

#include <QCoreApplication>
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

bool waitFor(const std::function<bool()>& predicate, int timeoutMs)
{
    QElapsedTimer timer;
    timer.start();
    while (!predicate())
    {
        if (timer.elapsed() > timeoutMs)
        {
            return false;
        }
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
    }
    return true;
}
} // namespace

int main(int argc, char** argv)
{
    QCoreApplication app { argc, argv };
    auto* registry = SuProcessRegistry::instance();
    const QString tool = gusuTestToolPath();

    SuProcessRunner runner;
    bool started = false;
    bool finished = false;
    SuProcessRunner::Result result;
    QEventLoop loop;
    QTimer::singleShot(5000, &loop, &QEventLoop::quit);
    QObject::connect(&runner, &SuProcessRunner::started, &app, [&started]()
    {
        started = true;
    });
    SuProcessRunner::Command command;
    command.program = tool;
    command.arguments = { QStringLiteral("--sleep-ms"), QStringLiteral("5000") };
    command.processKind = SuProcessKind::Build;
    command.processLabel = QStringLiteral("Build demo");
    command.originWindowId = QStringLiteral("window-1");

    check(runner.start(command,
                       [](SuProcessRunner::Channel, const QByteArray&)
    {
    },
                       [&](const SuProcessRunner::Result& value)
    {
        finished = true;
        result = value;
        loop.quit();
    }),
          QStringLiteral("the labeled process starts"));
    check(waitFor(
              [&started]()
    {
        return started;
    }, 3000),
          QStringLiteral("the started signal arrives"));
    check(waitFor(
              []()
    {
        return !SuProcessRegistry::instance()->processes().isEmpty();
    }, 3000),
          QStringLiteral("the running process is registered"));

    const QList<SuProcessInfo> processes = registry->processes();
    check(processes.size() == 1, QStringLiteral("the registry lists exactly one process"));
    if (!processes.isEmpty())
    {
        const SuProcessInfo& info = processes.constFirst();
        check(info.kind == SuProcessKind::Build && info.label == QStringLiteral("Build demo") && info.program == tool &&
                  info.pid > 0 && info.originWindowId == QStringLiteral("window-1"),
              QStringLiteral("the registry carries the process metadata"));
        registry->requestStop(info.id, false);
        check(waitFor(
                  [&finished]()
        {
            return finished;
        }, 5000),
              QStringLiteral("the registry stop terminates the process"));
        check(result.canceled, QStringLiteral("the stopped process is marked canceled"));
    }

    check(waitFor(
              []()
    {
        return SuProcessRegistry::instance()->processes().isEmpty();
    }, 3000),
          QStringLiteral("a finished process leaves the registry"));

    if (failures == 0)
    {
        QTextStream { stdout } << "passed\n";
    }
    return failures == 0 ? 0 : 1;
}
