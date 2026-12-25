// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// SuDapClient: framing, initialize/initialized ordering, launch/attach, response correlation,
// output/stopped events, an error response and adapter termination. Uses a fake Python adapter.

#include "SuDapClient.h"

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#include <QStringList>
#include <QTemporaryDir>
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

bool waitFor(const std::function<bool()>& predicate, int timeoutMs = 5000)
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
        QThread::msleep(5);
    }
    return true;
}
} // namespace

int main(int argc, char** argv)
{
    QCoreApplication app { argc, argv };
    QCoreApplication::setApplicationName(QStringLiteral("gusu-dap-client-test"));
    QCoreApplication::setOrganizationName(QStringLiteral("gusu"));

    const QString python = QStandardPaths::findExecutable(QStringLiteral("python3"));
    if (python.isEmpty())
    {
        QTextStream { stdout } << "skip: python3 is not available\n";
        return 77;
    }

    const QString script = QStringLiteral(GUSU_SOURCE_DIR) + QStringLiteral("/tests/fake_dap_adapter.py");
    if (!QFileInfo::exists(script))
    {
        QTextStream { stderr } << "FAIL: the fake adapter is missing: " << script << '\n';
        return 1;
    }

    SuDebugAdapterConfig adapter;
    adapter.program = python;
    adapter.arguments = { script };

    {
        SuDapClient client;
        bool adapterStarted = false;
        bool initialized = false;
        bool sessionStarted = false;
        bool stopped = false;
        bool ended = false;
        QStringList output;
        QString error;
        int capabilitiesCount = 0;

        QObject::connect(&client, &SuDapClient::adapterStarted, &client, [&adapterStarted]()
        {
            adapterStarted = true;
        });
        QObject::connect(&client, &SuDapClient::initialized, &client,
                         [&initialized, &capabilitiesCount](const QJsonObject& capabilities)
        {
            initialized = true;
            capabilitiesCount = capabilities.size();
        });
        QObject::connect(&client, &SuDapClient::sessionStarted, &client, [&sessionStarted]()
        {
            sessionStarted = true;
        });
        QObject::connect(&client, &SuDapClient::stopped, &client, [&stopped](const QString&, const QJsonObject&)
        {
            stopped = true;
        });
        QObject::connect(&client, &SuDapClient::output, &client, [&output](const QString&, const QString& text)
        {
            output.append(text);
        });
        QObject::connect(&client, &SuDapClient::sessionEnded, &client, [&ended](int, bool)
        {
            ended = true;
        });
        QObject::connect(&client, &SuDapClient::errorOccurred, &client, [&error](const QString& message)
        {
            error = message;
        });

        QString startError;
        check(client.start(adapter, &startError), QStringLiteral("the adapter starts: %1").arg(startError));
        check(waitFor(
                  [&adapterStarted]()
        {
            return adapterStarted;
        }),
              QStringLiteral("adapterStarted is emitted"));
        check(client.state() == SuDapClient::State::Starting,
              QStringLiteral("the client waits for startSession before initializing"));

        SuDebugLaunchRequest request;
        request.mode = SuDebugLaunchRequest::Mode::Launch;
        request.program = QStringLiteral("/bin/true");
        request.arguments = { QStringLiteral("--fake") };
        request.stopOnEntry = true;
        client.startSession(request);

        check(waitFor(
                  [&]()
        {
            return sessionStarted && stopped && !output.isEmpty();
        }),
              QStringLiteral("initialize, launch and the first events complete"));
        check(initialized && capabilitiesCount > 0, QStringLiteral("initialized carries the adapter capabilities"));
        check(client.capabilities().value(QStringLiteral("supportsVariableTypeEcho")).toBool(),
              QStringLiteral("initialize advertises supportsVariableType"));
        check(client.capabilities().value(QStringLiteral("supportsConfigurationDoneRequest")).toBool(),
              QStringLiteral("the client keeps the capability map"));
        check(client.state() == SuDapClient::State::Running, QStringLiteral("the session reaches Running"));
        check(output.join(QString()).contains(QStringLiteral("fake launch started")),
              QStringLiteral("launch output is delivered: %1").arg(output.join(QStringLiteral(" | "))));
        check(error.isEmpty(), QStringLiteral("the launch reports no protocol error: %1").arg(error));

        bool evaluateDone = false;
        bool evaluateSuccess = true;
        QString evaluateMessage;
        const bool sent = client.sendRequest(QStringLiteral("evaluate"),
                                             QJsonObject { { QStringLiteral("expression"), QStringLiteral("bad") } },
                                             [&](bool success, const QJsonObject&, const QString& message)
        {
            evaluateDone = true;
            evaluateSuccess = success;
            evaluateMessage = message;
        });
        check(sent, QStringLiteral("a request can be sent while the session runs"));
        check(waitFor(
                  [&evaluateDone]()
        {
            return evaluateDone;
        }),
              QStringLiteral("the error response is correlated"));
        check(!evaluateSuccess && evaluateMessage.contains(QStringLiteral("evaluation failed")),
              QStringLiteral("an adapter error keeps its message: %1").arg(evaluateMessage));

        client.stop();
        check(waitFor(
                  [&ended]()
        {
            return ended;
        }),
              QStringLiteral("stopping ends the adapter session"));
    }

    {
        SuDapClient client;
        bool sessionStarted = false;
        bool stopped = false;
        QStringList output;
        QObject::connect(&client, &SuDapClient::sessionStarted, &client, [&sessionStarted]()
        {
            sessionStarted = true;
        });
        QObject::connect(&client, &SuDapClient::stopped, &client, [&stopped](const QString&, const QJsonObject&)
        {
            stopped = true;
        });
        QObject::connect(&client, &SuDapClient::output, &client, [&output](const QString&, const QString& text)
        {
            output.append(text);
        });

        check(client.start(adapter), QStringLiteral("the adapter starts for attach"));
        SuDebugLaunchRequest attach;
        attach.mode = SuDebugLaunchRequest::Mode::Attach;
        attach.processId = 4242;
        client.startSession(attach);
        check(waitFor(
                  [&]()
        {
            return sessionStarted && stopped && output.join(QString()).contains(QStringLiteral("fake attached 4242"));
        }),
              QStringLiteral("attach sends the process id and receives events"));
        client.stop();
        waitFor([&client]()
        {
            return client.state() == SuDapClient::State::Terminated;
        });
    }

    {
        SuDapClient client;
        bool adapterStarted = false;
        bool launchAccepted = false;
        bool sessionStarted = false;
        bool breakpointsVerified = false;
        bool stepDone = false;
        QStringList output;
        QObject::connect(&client, &SuDapClient::adapterStarted, &client, [&adapterStarted]()
        {
            adapterStarted = true;
        });
        QObject::connect(&client, &SuDapClient::sessionStarted, &client, [&sessionStarted]()
        {
            sessionStarted = true;
        });
        QObject::connect(&client, &SuDapClient::breakpointsSet, &client,
                         [&breakpointsVerified](const QString&, const QJsonArray& verified)
        {
            breakpointsVerified =
                verified.size() == 1 && verified.first().toObject().value(QStringLiteral("verified")).toBool();
        });
        QObject::connect(&client, &SuDapClient::output, &client, [&output](const QString&, const QString& text)
        {
            output.append(text);
        });

        SuBreakpoint breakpoint;
        breakpoint.path = QStringLiteral("/tmp/gusu-breakpoints/main.cpp");
        breakpoint.line = 7;

        QObject::connect(&client, &SuDapClient::launchAccepted, &client, [&]()
        {
            launchAccepted = true;
            client.setBreakpoints(breakpoint.path, { breakpoint },
                                  [&client](bool success, const QJsonObject&, const QString&)
            {
                if (success)
                {
                    client.configurationDone();
                }
            });
        });

        check(client.start(adapter), QStringLiteral("the deferred session adapter starts"));
        check(waitFor(
                  [&adapterStarted]()
        {
            return adapterStarted;
        }),
              QStringLiteral("the deferred session adapter is running"));
        client.setDeferConfiguration(true);
        SuDebugLaunchRequest request;
        request.mode = SuDebugLaunchRequest::Mode::Launch;
        request.program = QStringLiteral("/bin/true");
        client.startSession(request);
        check(waitFor(
                  [&launchAccepted]()
        {
            return launchAccepted;
        }),
              QStringLiteral("launchAccepted is emitted when configuration is deferred"));
        check(!sessionStarted, QStringLiteral("launch alone does not start a deferred session"));
        check(waitFor(
                  [&]()
        {
            return sessionStarted && breakpointsVerified;
        }),
              QStringLiteral("setBreakpoints and configurationDone start the session"));
        check(output.join(QString()).contains(QStringLiteral("breakpoints 1")),
              QStringLiteral("the adapter receives the breakpoint: %1").arg(output.join(QStringLiteral(" | "))));
        check(output.join(QString()).contains(QStringLiteral("configured")),
              QStringLiteral("configurationDone reaches the adapter"));

        client.stepOver(1, [&stepDone](bool success, const QJsonObject&, const QString&)
        {
            stepDone = success;
        });
        check(waitFor(
                  [&stepDone]()
        {
            return stepDone;
        }),
              QStringLiteral("step over is acknowledged"));
        client.stop();
        waitFor([&client]()
        {
            return client.state() == SuDapClient::State::Terminated;
        });
    }

    {
        SuDapClient client;
        bool ended = false;
        QStringList errors;
        QObject::connect(&client, &SuDapClient::sessionEnded, &client, [&ended](int, bool)
        {
            ended = true;
        });
        QObject::connect(&client, &SuDapClient::errorOccurred, &client, [&errors](const QString& message)
        {
            errors.append(message);
        });

        SuDebugAdapterConfig exitAdapter;
        exitAdapter.program = python;
        exitAdapter.arguments = { script, QStringLiteral("--exit-after-launch") };
        check(client.start(exitAdapter), QStringLiteral("the exit-on-launch adapter starts"));
        SuDebugLaunchRequest request;
        request.program = QStringLiteral("/bin/true");
        client.startSession(request);
        check(waitFor(
                  [&ended]()
        {
            return ended;
        }, 5000),
              QStringLiteral("a terminated event closes the session without Stop"));
        check(client.state() == SuDapClient::State::Terminated, QStringLiteral("the client is terminated"));
        check(errors.isEmpty(), QStringLiteral("the automatic close reports no error"));
    }

    // A GDB-type launch waits for the symbol-file preload and forwards initialized before the
    // owner sends launch, so source breakpoints can be configured first (GDB 15 starts the
    // inferior as soon as launch arrives).
    {
        QTemporaryDir wrapperDirectory;
        const QString wrapperPath = wrapperDirectory.path() + QStringLiteral("/gdb");
        QFile wrapper { wrapperPath };
        check(wrapper.open(QIODevice::WriteOnly | QIODevice::Truncate),
              QStringLiteral("the GDB-named wrapper is writable"));
        wrapper.write(QStringLiteral("#!/bin/sh\nexec \"%1\" \"%2\" --echo-evaluate \"$@\"\n")
                          .arg(python, script)
                          .toUtf8());
        wrapper.close();
        check(QFile::setPermissions(wrapperPath, QFileDevice::ReadOwner | QFileDevice::WriteOwner |
                                                     QFileDevice::ExeOwner),
              QStringLiteral("the GDB-named wrapper is executable"));

        SuDapClient client;
        bool initialized = false;
        bool sessionStarted = false;
        QStringList output;
        QObject::connect(&client, &SuDapClient::initialized, &client, [&client, &initialized](const QJsonObject&)
        {
            initialized = true;
            client.launch();
        });
        QObject::connect(&client, &SuDapClient::sessionStarted, &client, [&sessionStarted]()
        {
            sessionStarted = true;
        });
        QObject::connect(&client, &SuDapClient::output, &client, [&output](const QString&, const QString& text)
        {
            output.append(text);
        });

        SuDebugAdapterConfig gdbAdapter;
        gdbAdapter.program = wrapperPath;
        check(client.start(gdbAdapter), QStringLiteral("the GDB-named adapter starts"));
        SuDebugLaunchRequest request;
        request.program = QStringLiteral("/bin/true");
        client.startSession(request);
        check(client.configurationBeforeLaunch(),
              QStringLiteral("a GDB launch waits for breakpoint configuration before launch"));
        check(waitFor(
                  [&initialized, &sessionStarted]()
        {
            return initialized && sessionStarted;
        }),
              QStringLiteral("the preload adapter reaches Running"));
        int preloadIndex = -1;
        int launchIndex = -1;
        for (int index = 0; index < output.size(); ++index)
        {
            if (preloadIndex < 0 && output.at(index).startsWith(QStringLiteral("evaluate file")))
            {
                preloadIndex = index;
            }
            if (output.at(index).contains(QStringLiteral("fake launch started")))
            {
                launchIndex = index;
            }
        }
        check(preloadIndex >= 0 && launchIndex >= 0 && preloadIndex < launchIndex,
              QStringLiteral("GDB preloads the symbol file before launch: %1")
                  .arg(output.join(QStringLiteral(" | "))));
        client.stop();
        waitFor([&client]()
        {
            return client.state() == SuDapClient::State::Terminated;
        });
    }

    if (failures == 0)
    {
        QTextStream { stdout } << "passed\n";
    }
    return failures == 0 ? 0 : 1;
}
