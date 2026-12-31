// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// Run console host: one page per run, output routing and finished-page reuse.

#include "SuBuildService.h"
#include "SuBuildTypes.h"
#include "SuEditorSettings.h"
#include "SuPlainTextViewer.h"
#include "SuRunConsole.h"
#include "SuRunConsoleHost.h"
#include "SuRunServiceImpl.h"
#include "SuTextEncoding.h"
#include "TestTools.h"

#include "SuServices.h"
#include "SuWindow.h"

#include <QAction>
#include <QApplication>
#include <QEventLoop>
#include <QIcon>
#include <QLineEdit>
#include <QSettings>
#include <QTemporaryDir>
#include <QTextStream>
#include <QTimer>
#include <QcwTabFolder.h>
#include <QcwView.h>
#include <QcwSettings.h>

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
    request.targetName = QStringLiteral("demo");
    request.executablePath = gusuTestToolPath();
    request.configurationId = QStringLiteral("debug");
    request.configurationLabel = QStringLiteral("Debug");
    request.workingDirectory = workingDirectory;
    request.arguments = arguments;
    return request;
}

QString pageText(SuRunConsoleHost* host, int index)
{
    const QList<SuRunConsole*> pages = host->findChildren<SuRunConsole*>();
    if (index < 0 || index >= pages.size())
    {
        return {};
    }
    return pages.at(index)->text();
}

/// A build service that completes every build immediately. The Run console's Run Again action
/// goes through SuBuildGate; recording the requests keeps that sequencing observable here.
class FakeBuildService : public SuBuildService
{
public:
    using SuBuildService::SuBuildService;

    bool build(const SuBuildRequest& request, QString* error) override
    {
        ++buildCount;
        lastRequest = request;
        SuBuildResult result;
        result.buildId = request.buildId;
        result.projectName = request.projectName;
        result.success = true;
        result.message = QStringLiteral("Build finished.");
        emit finished(result);
        if (error)
        {
            error->clear();
        }
        return true;
    }

    void cancel(const QString&) override
    {
    }

    SuBuildState stateForProject(const QString&) const override
    {
        return SuBuildState::Idle;
    }

    SuBuildRequest requestForProject(const QString& projectName, SuBuildAction action, QString* error) const override
    {
        return requestForProject(projectName, QStringLiteral("debug"), action, error);
    }

    SuBuildRequest requestForProject(const QString& projectName,
                                     const QString& configurationId,
                                     SuBuildAction action,
                                     QString* error) const override
    {
        SuBuildRequest request;
        request.projectName = projectName;
        request.action = action;
        request.configuration.id = configurationId;
        if (error)
        {
            error->clear();
        }
        return request;
    }

    QList<SuBuildConfiguration> configurationsForProject(const QString&, QString*) const override
    {
        return {};
    }

    QList<SuBuildArtifact> artifactsForProject(const QString&) const override
    {
        return {};
    }

    void refreshArtifacts(const QString&) override
    {
    }

    int buildCount { 0 };
    SuBuildRequest lastRequest;
};

} // namespace

int main(int argc, char** argv)
{
    QApplication app { argc, argv };

    {
        SuRunConsole console;
        console.setupUi(false);
        console.resize(480, 240);
        console.show();
        QApplication::setActiveWindow(&console);
        console.activateWindow();
        console.setInputEnabled(true);
        QCoreApplication::processEvents();
        auto* input = console.findChild<QLineEdit*>(QStringLiteral("runConsoleInput"));
        check(input != nullptr && input->hasFocus(), QStringLiteral("the visible input field takes focus"));
    }

    QTemporaryDir temporary;
    check(temporary.isValid(), QStringLiteral("temporary directory is available"));
    if (!temporary.isValid())
    {
        return 1;
    }

    {
        SuServices::resetForTesting();
        SuServices::add<SuRunService>(std::make_unique<SuRunServiceImpl>());
        SuServices::add<SuBuildService>(std::make_unique<FakeBuildService>());
        QString error;
        check(SuServices::startEager(&error), QStringLiteral("run service starts: %1").arg(error));

        SuWindow window;
        window.setId(QStringLiteral("run-console-test"));
        window.setupUi();
        check(window.sharedFolder() != nullptr, QStringLiteral("window has a shared folder"));
        if (!window.sharedFolder())
        {
            return 1;
        }

        auto* host = new SuRunConsoleHost;
        window.sharedFolder()->addTab(host, QStringLiteral("Run"), QIcon());
        check(host->pageCount() == 0, QStringLiteral("the host starts with no pages"));
        auto* hostWordWrap = host->findChild<QAction*>(QStringLiteral("runConsoleWordWrap"));
        check(hostWordWrap && hostWordWrap->isCheckable(),
              QStringLiteral("the run console toolbar has a Word Wrap toggle"));

        auto* service = SuServices::get<SuRunService>();
        check(service != nullptr, QStringLiteral("run service is reachable"));
        if (!service)
        {
            return 1;
        }

        const auto run = [&](const QStringList& arguments)
        {
            QEventLoop loop;
            QString runId;
            QString startError;
            QTimer::singleShot(5000, &loop, &QEventLoop::quit);
            QObject::connect(service, &SuRunService::finished, &loop, [&loop](const SuRunResult&)
            {
                loop.quit();
            });
            runId = service->start(requestFor(arguments, temporary.path()), host, &startError);
            check(!runId.isEmpty(), QStringLiteral("run starts: %1").arg(startError));
            if (!runId.isEmpty())
            {
                loop.exec();
            }
        };

        const QStringList counterArguments { QStringLiteral("--increment"), QStringLiteral("run-counter"),
                                             QStringLiteral("run ") };

        // The same command line (and working directory/environment) reuses the finished page,
        // while the command itself produces different output each time.
        run(counterArguments);
        check(host->pageCount() == 1, QStringLiteral("the first run creates one page"));
        check(host->isPageActive(0) == false, QStringLiteral("the finished page is inactive"));
        const QString firstText = pageText(host, 0);
        check(firstText.contains(QStringLiteral("run 1")), QStringLiteral("output reaches the page"));
        check(firstText.contains(QStringLiteral("exit code 0")), QStringLiteral("the result marker is appended"));
        check(!host->runIdAt(0).isEmpty(), QStringLiteral("the page keeps its run id"));

        auto* tabs = host->findChild<QcwTabFolder*>(QStringLiteral("runConsoleTabs"));
        check(tabs != nullptr, QStringLiteral("the host uses a QcwTabFolder for its pages"));
        if (tabs)
        {
            check(!tabs->tabIcon(0).isNull(), QStringLiteral("a run page carries a status dot icon"));
            check(tabs->isTabDetachable(0) == false, QStringLiteral("run pages cannot be detached"));
            check(tabs->features().testFlag(qcw::UseMRU) == false,
                  QStringLiteral("run pages keep their creation order"));
        }

        auto* runAction = host->findChild<QAction*>(QStringLiteral("runConsoleRun"));
        auto* stopAction = host->findChild<QAction*>(QStringLiteral("runConsoleStop"));
        check(runAction != nullptr, QStringLiteral("the host offers a Run Again action"));
        check(stopAction != nullptr, QStringLiteral("the host offers a Stop action"));
        if (runAction)
        {
            check(runAction->isEnabled(), QStringLiteral("Run Again is enabled for a finished page"));
        }
        if (stopAction)
        {
            check(!stopAction->isEnabled(), QStringLiteral("Stop is disabled after the command finished"));
        }
        if (hostWordWrap)
        {
            const bool oldWrap = SuEditorSettings::load().wordWrap;
            hostWordWrap->trigger();
            QCoreApplication::processEvents();
            check(SuEditorSettings::load().wordWrap != oldWrap,
                  QStringLiteral("the run console Word Wrap action toggles the setting"));
            if (auto* page = host->findChild<SuRunConsole*>())
            {
                check(page->viewer() && page->viewer()->wordWrap() == !oldWrap,
                      QStringLiteral("the run console page follows the toolbar Word Wrap action"));
            }
            hostWordWrap->trigger();
            QCoreApplication::processEvents();
            check(SuEditorSettings::load().wordWrap == oldWrap,
                  QStringLiteral("the run console Word Wrap action toggles back"));
        }

        run(counterArguments);
        check(host->pageCount() == 1, QStringLiteral("a finished page with the same key is reused"));
        const QString secondText = pageText(host, 0);
        check(secondText.contains(QStringLiteral("run 2")), QStringLiteral("reused page shows the new output"));
        check(!secondText.contains(QStringLiteral("run 1")), QStringLiteral("reused page clears the old output"));

        run(counterArguments);
        check(host->pageCount() == 1, QStringLiteral("the reused page stays a singleton for the key"));
        check(pageText(host, 0).contains(QStringLiteral("run 3")), QStringLiteral("reuse runs the command again"));

        // Run Again uses the page's stored request (executable, arguments, working directory)
        // without going through the Executables view.
        if (runAction)
        {
            QEventLoop loop;
            QTimer::singleShot(5000, &loop, &QEventLoop::quit);
            QObject::connect(service, &SuRunService::finished, &loop, [&loop](const SuRunResult&)
            {
                loop.quit();
            });
            runAction->trigger();
            loop.exec();
            check(host->pageCount() == 1, QStringLiteral("Run Again reuses the current page"));
            check(pageText(host, 0).contains(QStringLiteral("run 4")),
                  QStringLiteral("Run Again starts the page's program again"));
            auto* buildService = static_cast<FakeBuildService*>(SuServices::get<SuBuildService>());
            check(buildService && buildService->buildCount == 1 &&
                      buildService->lastRequest.projectName == QStringLiteral("project") &&
                      buildService->lastRequest.configuration.id == QStringLiteral("debug"),
                  QStringLiteral("Run Again builds the page's project first"));
        }

        run({ QStringLiteral("--print"), QStringLiteral("failed"), QStringLiteral("--exit"), QStringLiteral("3") });
        check(host->pageCount() == 2, QStringLiteral("a different command line gets its own page"));
        check(pageText(host, 1).contains(QStringLiteral("exit code 3")),
              QStringLiteral("the new page carries its own result marker"));

        // Stdin: the active page shows its input row; Enter sends one line and the page echoes it.
        QEventLoop inputLoop;
        QString inputRunId;
        bool inputWritten = false;
        QTimer::singleShot(5000, &inputLoop, &QEventLoop::quit);
        QObject::connect(service, &SuRunService::started, &inputLoop, [&](const SuRunInfo& info)
        {
            inputRunId = info.runId;
        });
        QObject::connect(service, &SuRunService::stateChanged, &inputLoop, [&](const QString& id, SuRunState state)
        {
            if (id != inputRunId || state != SuRunState::Running || inputWritten)
            {
                return;
            }
            auto* activeConsole = tabs ? qobject_cast<SuRunConsole*>(tabs->currentWidget()) : nullptr;
            auto* input =
                activeConsole ? activeConsole->findChild<QLineEdit*>(QStringLiteral("runConsoleInput")) : nullptr;
            check(input != nullptr && input->isEnabled(), QStringLiteral("the active run shows an input field"));
            if (input)
            {
                inputWritten = true;
                input->setText(QStringLiteral("hello"));
                QMetaObject::invokeMethod(input, "returnPressed");
            }
        });
        QObject::connect(service, &SuRunService::finished, &inputLoop, [&inputLoop](const SuRunResult&)
        {
            inputLoop.quit();
        });
        QString inputError;
        inputRunId = service->start(
            requestFor({ QStringLiteral("--read-line"), QStringLiteral("got:") }, temporary.path()), host, &inputError);
        check(!inputRunId.isEmpty(), QStringLiteral("the stdin run starts: %1").arg(inputError));
        if (!inputRunId.isEmpty())
        {
            inputLoop.exec();
        }
        const QList<SuRunConsole*> pages = host->findChildren<SuRunConsole*>();
        const QString inputText = pages.isEmpty() ? QString {} : pages.constLast()->text();
        check(inputWritten && inputText.contains(QStringLiteral("hello")) &&
                  inputText.contains(QStringLiteral("got:hello")),
              QStringLiteral("the run console sends stdin and echoes the line: %1").arg(inputText));
        auto* activeConsole = tabs ? qobject_cast<SuRunConsole*>(tabs->currentWidget()) : nullptr;
        auto* input = activeConsole ? activeConsole->findChild<QLineEdit*>(QStringLiteral("runConsoleInput")) : nullptr;
        check(input != nullptr && !input->isEnabled(),
              QStringLiteral("the input field disables when the run finishes"));

        // The configured tool encoding applies to both directions: stdin is encoded before it
        // reaches the child, and the child's stdout is decoded back into the console.
        {
            QSettings toolStore { QcwSettings::get() };
            const QVariant previousEncoding = toolStore.value(SuTextEncoding::ToolEncodingKey);
            toolStore.setValue(SuTextEncoding::ToolEncodingKey, QStringLiteral("GBK"));

            QEventLoop encodingLoop;
            QString encodingRunId;
            bool encodingInput = false;
            QTimer::singleShot(5000, &encodingLoop, &QEventLoop::quit);
            QObject::connect(service, &SuRunService::started, &encodingLoop, [&](const SuRunInfo& info)
            {
                encodingRunId = info.runId;
            });
            QObject::connect(service, &SuRunService::stateChanged, &encodingLoop,
                             [&](const QString& id, SuRunState state)
            {
                if (id != encodingRunId || state != SuRunState::Running || encodingInput)
                {
                    return;
                }
                auto* currentConsole = tabs ? qobject_cast<SuRunConsole*>(tabs->currentWidget()) : nullptr;
                auto* field =
                    currentConsole ? currentConsole->findChild<QLineEdit*>(QStringLiteral("runConsoleInput")) : nullptr;
                if (field)
                {
                    encodingInput = true;
                    field->setText(QString::fromUtf8("中文"));
                    QMetaObject::invokeMethod(field, "returnPressed");
                }
            });
            QObject::connect(service, &SuRunService::finished, &encodingLoop, [&encodingLoop](const SuRunResult&)
            {
                encodingLoop.quit();
            });
            QString encodingError;
            const QString encodingRunIdResult = service->start(
                requestFor({ QStringLiteral("--read-line-raw"), QStringLiteral("got:") }, temporary.path()), host,
                &encodingError);
            check(!encodingRunIdResult.isEmpty(), QStringLiteral("the GBK stdin run starts: %1").arg(encodingError));
            if (!encodingRunIdResult.isEmpty())
            {
                encodingLoop.exec();
            }
            const QList<SuRunConsole*> encodingPages = host->findChildren<SuRunConsole*>();
            const QString encodingText = encodingPages.isEmpty() ? QString {} : encodingPages.constLast()->text();
            check(encodingInput && encodingText.contains(QString::fromUtf8("got:中文")) &&
                      encodingText.count(QString::fromUtf8("中文")) >= 2,
                  QStringLiteral("GBK stdin is encoded and child output resolved: %1").arg(encodingText));

            if (previousEncoding.isValid() && !previousEncoding.toString().isEmpty())
            {
                toolStore.setValue(SuTextEncoding::ToolEncodingKey, previousEncoding);
            }
            else
            {
                toolStore.remove(SuTextEncoding::ToolEncodingKey);
            }
        }
    }

    SuServices::resetForTesting();

    if (failures == 0)
    {
        QTextStream { stdout } << "passed\n";
    }
    return failures == 0 ? 0 : 1;
}
