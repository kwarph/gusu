// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuDebugServiceImpl.h"

#include "SuDebuggerEntry.h"
#include "SuDebuggerScanner.h"
#include "SuDebuggerStore.h"

#include "SuBreakpointManager.h"
#include "SuBuildGate.h"
#include "SuBuildService.h"
#include "SuDapClient.h"
#include "SuDebugSession.h"
#include "SuProject.h"
#include "SuProjectManager.h"
#include "SuServices.h"

#include <QFileInfo>
#include <QSettings>
#include <QStringList>
#include <QWidget>

#include <QcwSettings.h>
#include <QcwView.h>
#include <QcwWindow.h>

#include <QApplication>

#include <utility>

QT_BEGIN_NAMESPACE

namespace
{
/// First debug start in a scope: discover the installed debuggers, persist them for the
/// Debugger page and choose a DAP-capable default. Rust prefers LLDB/lldb-dap; other scopes
/// take the first DAP-capable entry in scanner order. The scan is lazy so application startup
/// never waits for gdb/lldb version probes.
SuDebuggerEntry discoverDefaultDebugger(const QString& scope)
{
    const QList<SuDebuggerEntry> discovered = SuDebuggerScanner::scan(SuDebuggerScanner::standardKinds());
    if (discovered.isEmpty())
    {
        return {};
    }
    SuDebuggerStore::setEntries(scope, discovered);

    QList<SuDebuggerEntry> usable;
    for (const SuDebuggerEntry& candidate : discovered)
    {
        if (candidate.isValid() && candidate.dapSupported)
        {
            usable.append(candidate);
        }
    }
    if (usable.isEmpty())
    {
        return {};
    }

    SuDebuggerEntry chosen;
    if (scope == QLatin1String { "rust" })
    {
        for (const SuDebuggerEntry& candidate : std::as_const(usable))
        {
            if (candidate.type == QLatin1String { "LLDB" })
            {
                chosen = candidate;
                break;
            }
        }
    }
    if (!chosen.isValid())
    {
        chosen = usable.first();
    }
    SuDebuggerStore::setDefaultId(scope, chosen.id);
    return chosen;
}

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
} // namespace

SuDebugServiceImpl::SuDebugServiceImpl(QObject* parent) :
    SuDebugService { parent }, mBreakpoints(new SuBreakpointManager { this })
{
    connect(mBreakpoints, &SuBreakpointManager::changed, this, [this]()
    {
        if (!mClient || !isActive())
        {
            return;
        }
        if (mApplying)
        {
            mDirty = true;
            return;
        }
        applyBreakpoints(false);
    });
}

SuDebugServiceImpl::~SuDebugServiceImpl() = default;

QString SuDebugServiceImpl::serviceName() const
{
    return QStringLiteral("Debug");
}

SuBreakpointManager* SuDebugServiceImpl::breakpoints() const
{
    return mBreakpoints;
}

SuDebugSession* SuDebugServiceImpl::session() const
{
    return mSession;
}

bool SuDebugServiceImpl::startSession(QWidget* origin, const SuDebugLaunchRequest& request)
{
    if (mClient)
    {
        reportError(tr("A debug session is already active."));
        return false;
    }
    if (request.mode == SuDebugLaunchRequest::Mode::Launch && request.program.trimmed().isEmpty() &&
        request.moduleName.trimmed().isEmpty())
    {
        reportError(tr("The program to debug is empty."));
        return false;
    }
    if (request.mode == SuDebugLaunchRequest::Mode::Attach && request.processId <= 0)
    {
        reportError(tr("The process id to attach to is invalid."));
        return false;
    }

    const QSettings settings = QcwSettings::get();
    SuDebugAdapterConfig config;
    if (!request.adapterProgram.trimmed().isEmpty())
    {
        // Interpreted targets name their adapter directly (Python: the selected interpreter
        // with `-m debugpy.adapter`). This wins over the per-scope debugger store.
        config.program = request.adapterProgram;
        config.arguments = request.adapterArguments;
    }
    else if (settings.contains(QStringLiteral("gusu/debug/adapter")))
    {
        // Explicit override: the launch dialog and tests still win over the Debugger page.
        config.program = settings.value(QStringLiteral("gusu/debug/adapter")).toString();
        config.arguments = settings
                               .value(QStringLiteral("gusu/debug/adapterArguments"),
                                      QStringList { QStringLiteral("-i=dap"), QStringLiteral("-q") })
                               .toStringList();
    }
    else
    {
        // A project can override the workspace default through Project Properties; an id that
        // no longer exists falls back to the workspace default rather than failing the launch.
        SuDebuggerEntry entry;
        if (!request.debuggerId.isEmpty())
        {
            entry = SuDebuggerStore::entry(request.adapterScope, request.debuggerId);
        }
        if (!entry.isValid() && !request.adapterScope.isEmpty())
        {
            entry = SuDebuggerStore::defaultEntry(request.adapterScope);
        }
        if (!entry.isValid() && !request.adapterScope.isEmpty() && request.debuggerId.isEmpty())
        {
            entry = discoverDefaultDebugger(request.adapterScope);
        }
        if (entry.isValid())
        {
            if (!entry.dapSupported)
            {
                reportError(tr("The selected debugger does not support DAP: %1").arg(entry.name));
                return false;
            }
            config.program = entry.adapterProgram;
            config.arguments = entry.adapterArguments;
        }
    }
    if (config.program.trimmed().isEmpty())
    {
        config.program = QStringLiteral("gdb");
        config.arguments = { QStringLiteral("-i=dap"), QStringLiteral("-q") };
    }
    // debuginfod is opt-in for the adapter: distributions export DEBUGINFOD_URLS and a slow or
    // unreachable symbol server makes LLDB/GDB spend seconds (or minutes) before the first stop.
    // Clearing the variable keeps startup local; the Debugger page can turn it back on.
    if (!settings.value(QStringLiteral("gusu/debug/useDebuginfod"), false).toBool())
    {
        config.environment.insert(QStringLiteral("DEBUGINFOD_URLS"), QString());
    }
#if defined(Q_OS_WIN)
    // Official LLVM lldb-dap builds for Windows (19+) hang while their embedded Python
    // initialises sys.stdout through BufferedWriter::tell() on a pipe. Unbuffered stdio skips
    // that path and lets the adapter reach the DAP handshake. See LLVM issues #121722/#147039.
    const QString adapterName = QFileInfo { config.program }.fileName();
    if (adapterName.startsWith(QStringLiteral("lldb-dap"), Qt::CaseInsensitive) ||
        adapterName.startsWith(QStringLiteral("lldb-vscode"), Qt::CaseInsensitive))
    {
        config.environment.insert(QStringLiteral("PYTHONUNBUFFERED"), QStringLiteral("1"));
    }
#endif
    config.workingDirectory = request.workingDirectory;

    auto* client = new SuDapClient { this };
    mClient = client;
    mSession = new SuDebugSession { client, this };
    mOrigin = origin;
    if (QcwWindow* window = windowForOrigin(origin))
    {
        mOriginWindowId = window->id();
    }
    else
    {
        mOriginWindowId.clear();
    }
    mSentBreakpointPaths.clear();
    mPendingBreakpointRequests = 0;
    mConfigureAfterBreakpoints = false;
    mLaunchAfterBreakpoints = false;
    mStopAtMain = request.mode == SuDebugLaunchRequest::Mode::Launch && request.stopAtMain;
    mApplying = false;
    mDirty = false;
    mSessionRunning = false;
    mInferiorStarted = false;

    connect(client, &SuDapClient::initialized, this, [this]()
    {
        if (!mClient || !mClient->configurationBeforeLaunch() || mLaunchAfterBreakpoints)
        {
            return;
        }
        // GDB sends initialized before launch and starts the inferior as soon as launch arrives.
        // Configure the breakpoints now; finishConfiguration() sends the deferred launch.
        mLaunchAfterBreakpoints = true;
        applyBreakpoints(false);
    });
    connect(client, &SuDapClient::launchAccepted, this, [this]()
    {
        applyBreakpoints(true);
    });
    connect(client, &SuDapClient::sessionStarted, this, [this]()
    {
        // configurationDone was answered; from now on stdout/stderr can be the debuggee's.
        mSessionRunning = true;
        emit sessionStarted();
        emit activeChanged(true);
    });
    connect(client, &SuDapClient::output, this, [this](const QString& category, const QString& text)
    {
        emit output(outputCategory(category, text), text);
    });
    connect(client, &SuDapClient::processStarted, this, [this]()
    {
        // GDB 15 starts the inferior on launch, before configurationDone is answered, so a
        // debuggee's first output can precede sessionStarted().
        mInferiorStarted = true;
    });
    connect(client, &SuDapClient::stopped, this, [this](const QString& reason, const QJsonObject&)
    {
        emit stopped(reason);
    });
    connect(client, &SuDapClient::continued, this, [this](const QJsonObject&)
    {
        emit continued();
    });
    connect(client, &SuDapClient::errorOccurred, this, [this](const QString& message)
    {
        emit errorOccurred(message);
    });
    connect(client, &SuDapClient::sessionEnded, this, [this](int, bool)
    {
        emit sessionEnded();
        emit activeChanged(false);
        mOrigin = nullptr;
        if (mSession)
        {
            mSession->deleteLater();
            mSession = nullptr;
        }
        mSentBreakpointPaths.clear();
        mPendingBreakpointRequests = 0;
        mLaunchAfterBreakpoints = false;
        mStopAtMain = false;
        mApplying = false;
        mDirty = false;
        mOriginWindowId.clear();
        mSessionRunning = false;
        mInferiorStarted = false;
        if (mClient)
        {
            mClient->deleteLater();
            mClient = nullptr;
        }
        startPendingRelaunch();
    });

    QString error;
    if (!client->start(config, &error))
    {
        mClient = nullptr;
        client->deleteLater();
        reportError(error.isEmpty() ? tr("The debug adapter could not be started.") : error);
        return false;
    }
    emit sessionStarting();
    client->startSession(request);
    // GDB launches need breakpoints before launch; adapters that send initialized after launch
    // (lldb-dap) keep the deferred configuration path.
    client->setDeferConfiguration(!client->configurationBeforeLaunch());
    mLastRequest = request;
    return true;
}

void SuDebugServiceImpl::stopSession()
{
    if (!mClient)
    {
        return;
    }
    mClient->stop();
}

bool SuDebugServiceImpl::isActive() const
{
    return mClient && mClient->isRunning();
}

QString SuDebugServiceImpl::originWindowId() const
{
    return mOriginWindowId;
}

SuDebugLaunchRequest SuDebugServiceImpl::lastRequest() const
{
    return mLastRequest;
}

bool SuDebugServiceImpl::relaunch(QWidget* origin)
{
    if (mLastRequest.mode != SuDebugLaunchRequest::Mode::Launch ||
        (mLastRequest.program.trimmed().isEmpty() && mLastRequest.moduleName.trimmed().isEmpty()))
    {
        reportError(tr("There is no previous launch configuration to relaunch."));
        return false;
    }

    // Relaunch is a debug start: rebuild the owning project first. Attach and out-of-workspace
    // programs skip the build. The gate joins an already-running build of that project and only
    // calls back after a successful build, so the adapter never starts an older binary.
    auto* build = SuServices::get<SuBuildService>();
    SuProject* project = projectManager->containingProject(mLastRequest.program);
    if (!build || !project)
    {
        return startRelaunch(origin);
    }

    if (!mLaunchGate)
    {
        mLaunchGate = new SuBuildGate { this };
    }
    mLaunchGate->setBuildService(build);

    const QPointer<QWidget> originGuard { origin };
    mLaunchGate->buildBeforeLaunch(project->name(), {}, [this, originGuard](bool success, const QString& message)
    {
        if (!success)
        {
            reportError(message);
            return;
        }
        startRelaunch(originGuard.data());
    });
    return true;
}

bool SuDebugServiceImpl::startRelaunch(QWidget* origin)
{
    if (!mClient)
    {
        return startSession(origin, mLastRequest);
    }

    // The adapter must go away before a new one can be started; remember the intent and pick it
    // up in sessionEnded so Relaunch also works while the session is running.
    mRelaunchPending = true;
    mRelaunchOrigin = origin;
    stopSession();
    return true;
}

QString SuDebugServiceImpl::outputCategory(const QString& category, const QString& text) const
{
    if (category != QStringLiteral("stdout") && category != QStringLiteral("stderr"))
    {
        return category;
    }

    // GDB 15 starts the inferior on launch, before configurationDone is answered, so use the DAP
    // process event as the second "the debuggee exists" signal.
    if (!mSessionRunning && !mInferiorStarted)
    {
        return QStringLiteral("console");
    }

    // GDB also prints these on stdout when the user edits breakpoints during a session; they
    // still belong to the Debugger Console, not to the program page.
    static const QStringList prefixes { QStringLiteral("No source file named "),
                                        QStringLiteral("No symbol table is loaded."), QStringLiteral("Breakpoint ") };
    for (const QString& prefix : prefixes)
    {
        if (text.startsWith(prefix))
        {
            return QStringLiteral("console");
        }
    }
    if (text.startsWith(QStringLiteral("Function \"")) && text.contains(QStringLiteral("not defined")))
    {
        return QStringLiteral("console");
    }
    return category;
}

void SuDebugServiceImpl::startPendingRelaunch()
{
    if (!mRelaunchPending)
    {
        return;
    }
    mRelaunchPending = false;
    QWidget* origin = mRelaunchOrigin.data();
    mRelaunchOrigin = nullptr;
    startSession(origin, mLastRequest);
}

void SuDebugServiceImpl::applyBreakpoints(bool configureAfter)
{
    if (!mClient || !mClient->isRunning())
    {
        return;
    }

    QStringList paths;
    for (const SuBreakpoint& breakpoint : mBreakpoints->breakpoints())
    {
        if (!paths.contains(breakpoint.path))
        {
            paths.append(breakpoint.path);
        }
    }
    for (const QString& path : std::as_const(mSentBreakpointPaths))
    {
        if (!paths.contains(path))
        {
            paths.append(path);
        }
    }

    mApplying = true;
    mDirty = false;
    mConfigureAfterBreakpoints = configureAfter;
    mPendingBreakpointRequests = 0;

    for (const QString& path : std::as_const(paths))
    {
        ++mPendingBreakpointRequests;
        const bool written = mClient->setBreakpoints(path, mBreakpoints->breakpointsForPath(path),
                                                     [this](bool success, const QJsonObject&, const QString& message)
        {
            onBreakpointRequestFinished(success, message);
        });
        if (!written)
        {
            --mPendingBreakpointRequests;
            mApplying = false;
            reportError(tr("The breakpoint request could not be sent to the adapter."));
            return;
        }
    }

    if (mStopAtMain && mClient->capabilities().value(QStringLiteral("supportsFunctionBreakpoints")).toBool())
    {
        ++mPendingBreakpointRequests;
        const bool written = mClient->setFunctionBreakpoints(
            { QStringLiteral("main") }, [this](bool success, const QJsonObject&, const QString& message)
        {
            onBreakpointRequestFinished(success, message);
        });
        if (!written)
        {
            --mPendingBreakpointRequests;
            mApplying = false;
            reportError(tr("The main breakpoint request could not be sent to the adapter."));
            return;
        }
    }

    for (const QString& path : std::as_const(paths))
    {
        mSentBreakpointPaths.insert(path);
    }

    if (mPendingBreakpointRequests == 0)
    {
        mApplying = false;
        finishConfiguration();
    }
}

void SuDebugServiceImpl::onBreakpointRequestFinished(bool success, const QString& message)
{
    --mPendingBreakpointRequests;
    if (!success)
    {
        mApplying = false;
        reportError(message.isEmpty() ? tr("The adapter rejected a breakpoint.") : message);
        return;
    }
    if (mPendingBreakpointRequests > 0)
    {
        return;
    }
    mApplying = false;
    finishConfiguration();
    if (mDirty)
    {
        mDirty = false;
        applyBreakpoints(false);
    }
}

void SuDebugServiceImpl::finishConfiguration()
{
    if (!mClient || !mClient->isRunning())
    {
        return;
    }
    if (mLaunchAfterBreakpoints)
    {
        // A breakpoint edit made while the requests were in flight must be sent before the
        // inferior starts; onBreakpointRequestFinished() will apply it first.
        if (mDirty)
        {
            return;
        }
        mLaunchAfterBreakpoints = false;
        if (!mClient->launch())
        {
            reportError(tr("The debug adapter is not ready for the launch request."));
        }
        return;
    }
    if (mConfigureAfterBreakpoints)
    {
        mConfigureAfterBreakpoints = false;
        mClient->configurationDone();
    }
}

void SuDebugServiceImpl::reportError(const QString& message)
{
    emit errorOccurred(message);
}

QT_END_NAMESPACE
