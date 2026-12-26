// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// Optional integration smoke for the real DAP adapter: gdb -i=dap. Skips when GDB is missing
// or older than 14. GDB sends initialized before launch and GDB 15 starts the inferior as soon
// as launch arrives, so the client must expose initialized first and send launch only when the
// owner has configured breakpoints.

#include "SuDapClient.h"
#include "TestTools.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTextStream>
#include <QThread>

#include <functional>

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
        QThread::msleep(10);
    }
    return true;
}
} // namespace

int main(int argc, char** argv)
{
    QCoreApplication app { argc, argv };
    QCoreApplication::setApplicationName(QStringLiteral("gusu-dap-gdb-test"));
    QCoreApplication::setOrganizationName(QStringLiteral("gusu"));

    const QString gdb = QStandardPaths::findExecutable(QStringLiteral("gdb"));
    if (gdb.isEmpty())
    {
        QTextStream { stdout } << "skip: gdb is not available\n";
        return 77;
    }

    QProcess version;
    version.start(gdb, { QStringLiteral("--version") });
    if (!version.waitForFinished(3000))
    {
        QTextStream { stdout } << "skip: gdb --version did not answer\n";
        return 77;
    }
    const QString versionText = QString::fromUtf8(version.readAllStandardOutput());
    const QRegularExpressionMatch match = QRegularExpression(QStringLiteral("(\\d+)\\.\\d+")).match(versionText);
    if (!match.hasMatch() || match.captured(1).toInt() < 14)
    {
        QTextStream { stdout } << "skip: gdb 14 or newer is required for -i=dap\n";
        return 77;
    }
    SuDapClient client;
    bool adapterStarted = false;
    bool initialized = false;
    bool sessionStarted = false;
    bool sessionEnded = false;
    QStringList errors;
    QObject::connect(&client, &SuDapClient::adapterStarted, &client, [&adapterStarted]() { adapterStarted = true; });
    QObject::connect(&client, &SuDapClient::initialized, &client, [&initialized](const QJsonObject&)
    {
        initialized = true;
    });
    QObject::connect(&client, &SuDapClient::sessionStarted, &client, [&sessionStarted]() { sessionStarted = true; });
    QObject::connect(&client, &SuDapClient::sessionEnded, &client, [&sessionEnded](int, bool) { sessionEnded = true; });
    QObject::connect(&client, &SuDapClient::errorOccurred, &client, [&errors](const QString& message)
    {
        errors.append(message);
    });

    SuDebugAdapterConfig config;
    config.program = gdb;
    config.arguments = { QStringLiteral("-i=dap"), QStringLiteral("-q") };
    QString startError;
    check(client.start(config, &startError), QStringLiteral("gdb starts: %1").arg(startError));
    check(waitFor([&adapterStarted]() { return adapterStarted; }, 5000),
          QStringLiteral("gdb's DAP adapter reports started"));

    SuDebugLaunchRequest request;
    request.mode = SuDebugLaunchRequest::Mode::Launch;
    // A short-lived program can exit before GDB answers configurationDone (GDB 15 starts the
    // inferior on launch); a long sleep keeps the session alive long enough to observe the
    // Running state without depending on stopOnEntry, which GDB 15 does not implement.
    request.program = gusuTestToolPath();
    request.arguments = { QStringLiteral("--sleep-ms"), QStringLiteral("30000") };
    client.startSession(request);

    check(waitFor([&initialized]() { return initialized; }, 15000),
          QStringLiteral("gdb sends initialized before launch"));
    check(client.configurationBeforeLaunch(),
          QStringLiteral("a GDB launch configures breakpoints before launch"));
    check(client.launch(), QStringLiteral("the launch request is sent after configuration"));
    check(waitFor([&sessionStarted]() { return sessionStarted; }, 15000),
          QStringLiteral("the real gdb session reaches Running after configurationDone"));
    check(client.state() == SuDapClient::State::Running, QStringLiteral("the client state is Running"));
    check(!client.capabilities().isEmpty(), QStringLiteral("gdb capabilities were received"));
    check(errors.isEmpty(), QStringLiteral("gdb reports no adapter error: %1").arg(errors.join(QStringLiteral(" | "))));
    client.stop();
    check(waitFor([&sessionEnded]() { return sessionEnded; }, 5000), QStringLiteral("gdb disconnects cleanly"));

    if (failures == 0)
    {
        QTextStream { stdout } << "passed\n";
    }
    return failures == 0 ? 0 : 1;
}
