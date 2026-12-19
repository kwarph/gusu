// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// Optional integration smoke for the real DAP adapter: gdb -i=dap. Skips when GDB is missing
// or older than 14. This is the regression test for GDB's delayed launch response: launch is
// acknowledged only after configurationDone, so the client must send configurationDone without
// waiting for the launch response.

#include "SuDapClient.h"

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
    const QRegularExpressionMatch match = QRegularExpression(QStringLiteral("GDB\\) (\\d+)")).match(versionText);
    if (!match.hasMatch() || match.captured(1).toInt() < 14)
    {
        QTextStream { stdout } << "skip: gdb 14 or newer is required for -i=dap\n";
        return 77;
    }

    SuDapClient client;
    bool adapterStarted = false;
    bool sessionStarted = false;
    bool sessionEnded = false;
    bool stopped = false;
    QStringList errors;
    QObject::connect(&client, &SuDapClient::adapterStarted, &client, [&adapterStarted]() { adapterStarted = true; });
    QObject::connect(&client, &SuDapClient::sessionStarted, &client, [&sessionStarted]() { sessionStarted = true; });
    QObject::connect(&client, &SuDapClient::sessionEnded, &client, [&sessionEnded](int, bool) { sessionEnded = true; });
    QObject::connect(&client, &SuDapClient::stopped, &client, [&stopped](const QString&, const QJsonObject&) { stopped = true; });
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
    request.program = QStringLiteral("/bin/true");
    request.stopOnEntry = true;
    client.startSession(request);

    check(waitFor([&sessionStarted]() { return sessionStarted; }, 15000),
          QStringLiteral("the real gdb session reaches Running after configurationDone"));
    check(client.state() == SuDapClient::State::Running, QStringLiteral("the client state is Running"));
    check(!client.capabilities().isEmpty(), QStringLiteral("gdb capabilities were received"));
    check(waitFor([&stopped]() { return stopped; }, 10000), QStringLiteral("gdb stops at entry"));
    check(errors.isEmpty(), QStringLiteral("gdb reports no adapter error: %1").arg(errors.join(QStringLiteral(" | "))));

    client.stop();
    check(waitFor([&sessionEnded]() { return sessionEnded; }, 5000), QStringLiteral("gdb disconnects cleanly"));

    if (failures == 0)
    {
        QTextStream { stdout } << "passed\n";
    }
    return failures == 0 ? 0 : 1;
}
