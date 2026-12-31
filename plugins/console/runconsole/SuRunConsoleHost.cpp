// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuRunConsoleHost.h"

#include "SuBuildGate.h"
#include "SuBuildService.h"
#include "SuDebugService.h"
#include "SuEditorSettings.h"
#include "SuRunConsole.h"
#include "SuRunService.h"
#include "SuTextEncoding.h"

#include "SuServices.h"

#include "SuIconNames.h"
#include "SuIcons.h"
#include "SuToolBar.h"

#include <QcwWindow.h>
#include <QcwTabFolder.h>

#include <QAction>
#include <QColor>
#include <QDateTime>
#include <QFileInfo>
#include <QIcon>
#include <QLabel>
#include <QMenu>
#include <QMessageBox>
#include <QSet>
#include <QStatusBar>
#include <QTimer>
#include <QToolBar>
#include <QVBoxLayout>
#include <QComboBox>

QT_BEGIN_NAMESPACE

namespace
{

constexpr int FinishedPageCap = 10;

// The run console uses fixed colors for the run/stop affordances and the tab status dot: green
// means the process is active, red means Stop is available, and gray means idle/disabled. They
// deliberately do not follow the light/dark palette so "running" reads the same in both themes.
const QColor RunningColor { 0x2e, 0xa0, 0x43 };
const QColor StopColor { 0xe5, 0x48, 0x4d };
const QColor IdleColor { 0x8a, 0x8a, 0x8a };

} // namespace

SuRunConsoleHost::SuRunConsoleHost(QWidget* parent) :
    QcwView { parent }
{
    setWindowTitle(tr("Run"));
    setAccessibleName(tr("Run"));
    setAccessibleDescription(tr("Output of the programs started from this window."));

    auto* layout = new QVBoxLayout { this };
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    mTabs = new QcwTabFolder { this };
    mTabs->setObjectName(QStringLiteral("runConsoleTabs"));
    auto features = mTabs->features();
    // QcwTabFolder defaults to a dock-like folder: MRU tab order, movable/detachable tabs and
    // dropping tabs into other folders. The run pages are an ordered history owned by mPages,
    // so keep the tab order stable and the pages local to this host, matching the QTabWidget
    // behavior this replaces.
    features.setFlag(qcw::Maximizable, false);
    features.setFlag(qcw::Minimizable, false);
    features.setFlag(qcw::UseMRU, false);
    features.setFlag(qcw::TabsMovable, false);
    features.setFlag(qcw::AcceptDroppedTabs, false);
    features.setFlag(qcw::ShowIcon, true);
    mTabs->setFeatures(features);

    mTabs->setAccessibleName(tr("Run pages"));

    mPlaceholder = new QLabel { this };
    mPlaceholder->setAlignment(Qt::AlignCenter);
    mPlaceholder->setWordWrap(true);
    mPlaceholder->setObjectName(QStringLiteral("runConsolePlaceholder"));

    mTabs->setPlaceholder(mPlaceholder);

    layout->addWidget(mTabs);

    mToolBar = new SuToolBar { this };
    mToolBar->setObjectName(QStringLiteral("runConsoleToolBar"));
    mToolBar->setToolButtonStyle(Qt::ToolButtonIconOnly);
    mToolBar->setMovable(false);
    mToolBar->setFloatable(false);

    mRunAction = new QAction { tr("Run Again"), this };
    mRunAction->setObjectName(QStringLiteral("runConsoleRun"));
    mRunAction->setIcon(SuIcons::icon(SuIconNames::Play, RunningColor));
    mRunAction->setEnabled(false);
    connect(mRunAction, &QAction::triggered, this, &SuRunConsoleHost::rerunCurrentPage);
    mToolBar->addAction(mRunAction);

    mStopAction = new QAction { tr("Stop"), this };
    mStopAction->setObjectName(QStringLiteral("runConsoleStop"));
    mStopAction->setIcon(SuIcons::icon(SuIconNames::Stop, IdleColor));
    mStopAction->setEnabled(false);
    connect(mStopAction, &QAction::triggered, this, [this]()
    {
        Page* page = currentPage();
        if (!page || !page->active)
        {
            return;
        }
        if (page->isDebug)
        {
            if (mDebug)
            {
                mDebug->stopSession();
            }
        }
        else if (mService)
        {
            mService->terminate(page->runId);
        }
        emit runStopRequested(page->runId);
        mStopAction->setEnabled(false);
        mStopAction->setIcon(SuIcons::icon(SuIconNames::Stop, IdleColor));
    });
    mToolBar->addAction(mStopAction);

    mClearAction = new QAction { tr("Clear"), this };
    mClearAction->setObjectName(QStringLiteral("runConsoleClear"));
    mClearAction->setIcon(SuIcons::icon(SuIconNames::Clear));
    connect(mClearAction, &QAction::triggered, this, [this]()
    {
        if (Page* page = currentPage())
        {
            page->console->clear();
        }
    });
    mToolBar->addAction(mClearAction);

    mClosePageAction = new QAction { tr("Close Page"), this };
    mClosePageAction->setObjectName(QStringLiteral("runConsoleClosePage"));
    mClosePageAction->setIcon(SuIcons::icon(SuIconNames::CloseSmall));
    connect(mClosePageAction, &QAction::triggered, this, [this]()
    {
        closePage(currentTabIndex());
    });
    mToolBar->addAction(mClosePageAction);

    mToolBar->addSeparator();
    mWordWrapAction = SuEditorSettings::createWordWrapAction(this);
    mWordWrapAction->setObjectName(QStringLiteral("runConsoleWordWrap"));
    mToolBar->addAction(mWordWrapAction);

    connect(mTabs, &QcwTabFolder::tabCloseRequested, this, &SuRunConsoleHost::closePage);
    connect(mTabs, &QcwTabFolder::currentChanged, this, [this](int)
    {
        updateToolBar();
    });

    // A run page is not a dock view: the tab menu still offers the host actions.
    if (QMenu* menu = mTabs->tabMenu())
    {
        mTabs->setTabActionState(QcwTabActionIds::FolderSettings, qcw::TabActionState::Hidden);

        menu->addSeparator();
        menu->addAction(mRunAction);
    }

    updateToolBar();
    doRetranslateUi();

    // The service is Eager and normally ready before a window exists. Try again after the view
    // is attached to its window, and once more when the event loop starts.
    attachService();
    QTimer::singleShot(0, this, [this]()
    {
        attachService();
    });
}

SuRunConsoleHost::~SuRunConsoleHost()
{
    if (mService)
    {
        for (Page* page : std::as_const(mPages))
        {
            if (page->active)
            {
                mService->terminate(page->runId);
            }
        }
    }

    // The consoles are panes of mTabs, which QcwTabFolder releases when the host (and with it
    // the folder) is destroyed. Deleting them here would leave the folder holding dangling tab
    // pointers; only the page bookkeeping belongs to this destructor.
    for (Page* page : std::as_const(mPages))
    {
        delete page;
    }
    mPages.clear();
    mPageByRun.clear();
    mPageByConsole.clear();
}

QToolBar* SuRunConsoleHost::topRightToolBar() const
{
    return mToolBar;
}

int SuRunConsoleHost::pageCount() const
{
    return mPages.size();
}

QString SuRunConsoleHost::runIdAt(int index) const
{
    if (index < 0 || index >= mPages.size())
    {
        return {};
    }
    return mPages.at(index)->runId;
}

bool SuRunConsoleHost::isPageActive(int index) const
{
    return index >= 0 && index < mPages.size() && mPages.at(index)->active;
}

void SuRunConsoleHost::attachService()
{
    if (!mService)
    {
        mService = SuServices::get<SuRunService>();
        if (mService)
        {
            connect(mService, &SuRunService::started, this, &SuRunConsoleHost::onStarted);
            connect(mService, &SuRunService::output, this, &SuRunConsoleHost::onOutput);
            connect(mService, &SuRunService::stateChanged, this, &SuRunConsoleHost::onStateChanged);
            connect(mService, &SuRunService::finished, this, &SuRunConsoleHost::onFinished);
        }
    }

    if (!mDebug)
    {
        mDebug = SuServices::get<SuDebugService>();
        if (mDebug)
        {
            connect(mDebug, &SuDebugService::sessionStarted, this, &SuRunConsoleHost::onDebugSessionStarted);
            connect(mDebug, &SuDebugService::sessionEnded, this, &SuRunConsoleHost::onDebugSessionEnded);
            connect(mDebug, &SuDebugService::output, this, &SuRunConsoleHost::onDebugOutput);
            if (mDebug->isActive())
            {
                onDebugSessionStarted();
            }
        }
    }
    updateToolBar();
}

void SuRunConsoleHost::onDebugSessionStarted()
{
    if (!mDebug)
    {
        return;
    }
    const QString windowId = owningWindow() ? owningWindow()->id() : QString {};
    if (mDebug->originWindowId() != windowId)
    {
        return;
    }

    const SuDebugLaunchRequest request = mDebug->lastRequest();

    QString title;
    QString toolTip;
    QString header;
    if (request.mode == SuDebugLaunchRequest::Mode::Launch)
    {
        title = QFileInfo { request.program }.completeBaseName();
        if (title.isEmpty())
        {
            title = tr("Debug");
        }
        title += tr(" (Debug)");
        toolTip = request.program;

        QString command = request.program;
        if (!request.arguments.isEmpty())
        {
            command += QLatin1Char { ' ' } + request.arguments.join(QLatin1Char { ' ' });
        }
        header = QStringLiteral("$ %1\n[working directory: %2]\n\n").arg(command, request.workingDirectory);
    }
    else
    {
        title = tr("Attached Process (Debug)");
        toolTip = tr("attached to process %1").arg(request.processId);
        header = tr("[attached to process %1]\n\n").arg(request.processId);
    }

    Page* page = mDebugPage;
    if (!page)
    {
        auto* console = new SuRunConsole { mTabs };
        console->setupUi(false);
        console->setInputEnabled(false);

        page = new Page;
        page->console = console;
        page->runId = QStringLiteral("debug");
        page->reuseKey = QStringLiteral("debug");
        page->isDebug = true;
        page->title = uniqueTitle(title);
        page->active = true;
        page->state = SuRunState::Starting;

        const int index = mTabs->addTab(console, page->title, SuIcons::icon(SuIconNames::CircleFilled, RunningColor));
        mTabs->setTabToolTip(index, toolTip);
        mTabs->setTabDetachable(index, false);
        mPages.append(page);
        mPageByConsole.insert(console, page);
        mDebugPage = page;
    }
    else if (page->active)
    {
        // The page was created on demand from the debuggee's first output event, which can
        // arrive before sessionStarted; keep that output instead of restarting the page.
        const int index = mTabs->indexOf(page->console);
        if (index >= 0)
        {
            mTabs->setTabText(index, title);
            mTabs->setTabToolTip(index, toolTip);
        }
        updateToolBar();
        return;
    }
    else
    {
        page->console->clear();
        const int index = mTabs->indexOf(page->console);
        if (index >= 0)
        {
            mTabs->setTabText(index, title);
            mTabs->setTabToolTip(index, toolTip);
        }
    }

    page->info.runId = page->runId;
    page->info.originWindowId = windowId;
    page->info.targetName = QFileInfo { request.program }.completeBaseName();
    page->info.executablePath = request.program;
    page->info.workingDirectory = request.workingDirectory;
    page->info.arguments = request.arguments;
    page->info.environment = request.environment;
    page->active = true;
    page->state = SuRunState::Running;
    page->finishedAt = {};
    updateTabStatus(page);
    page->console->append(header);

    const int index = mTabs->indexOf(page->console);
    if (index >= 0)
    {
        mTabs->setCurrentIndex(index);
    }
    updateToolBar();
}

void SuRunConsoleHost::onDebugSessionEnded()
{
    if (!mDebugPage)
    {
        return;
    }
    Page* page = mDebugPage;
    if (page->console)
    {
        page->console->append(QStringLiteral("\n[debug session ended]\n"));
    }
    page->active = false;
    page->state = SuRunState::Finished;
    page->finishedAt = QDateTime::currentDateTimeUtc();
    updateTabStatus(page);
    updateToolBar();
}

void SuRunConsoleHost::onDebugOutput(const QString& category, const QString& text)
{
    // The adapter can emit the debuggee's first output before configurationDone (and therefore
    // before sessionStarted), so the page is created on demand when the session is already
    // active. onDebugSessionStarted() filters sessions of other windows.
    if (!mDebugPage && mDebug && mDebug->isActive())
    {
        onDebugSessionStarted();
    }
    if (!mDebugPage || !mDebugPage->console || text.isEmpty())
    {
        return;
    }
    // Only the debuggee's streams belong here; the Debugger Console shows the adapter's own
    // messages and the REPL.
    if (category != QStringLiteral("stdout") && category != QStringLiteral("stderr"))
    {
        return;
    }
    mDebugPage->console->append(text);
}

void SuRunConsoleHost::onStarted(const SuRunInfo& info)
{
    const QString windowId = owningWindow() ? owningWindow()->id() : QString {};
    if (info.originWindowId != windowId)
    {
        return;
    }

    const QString key = reuseKeyFor(info);
    Page* reusable = nullptr;
    bool activeSameKey = false;
    for (auto it = mPages.crbegin(); it != mPages.crend(); ++it)
    {
        Page* page = *it;
        if (page->reuseKey != key)
        {
            continue;
        }
        if (page->active)
        {
            activeSameKey = true;
        }
        else if (!reusable)
        {
            reusable = page;
        }
    }

    // A run with the same key while another one is still active gets a fresh page; reuse is
    // only for a finished page. If several finished pages exist, the last-created one wins.
    if (activeSameKey)
    {
        reusable = nullptr;
    }

    if (reusable)
    {
        reusePage(reusable, info);
    }
    else
    {
        createPage(info, key);
    }

    retireFinishedPages();
    updateToolBar();
}

void SuRunConsoleHost::onOutput(const SuRunOutput& output)
{
    Page* page = pageForRun(output.runId);
    if (!page || !page->console)
    {
        return;
    }
    page->console->append(output.text);
}

void SuRunConsoleHost::onStateChanged(const QString& runId, SuRunState state)
{
    Page* page = pageForRun(runId);
    if (!page)
    {
        return;
    }

    page->state = state;
    page->active = state != SuRunState::Finished;
    if (page->console)
    {
        page->console->setInputEnabled(state == SuRunState::Running && !page->isDebug);
    }
    updateTabStatus(page);
    updateToolBar();
}

void SuRunConsoleHost::onFinished(const SuRunResult& result)
{
    Page* page = pageForRun(result.runId);
    if (!page)
    {
        return;
    }

    appendResultMarker(page->console, result);
    page->active = false;
    page->state = SuRunState::Finished;
    if (page->console)
    {
        page->console->setInputEnabled(false);
    }
    page->finishedAt = QDateTime::currentDateTimeUtc();
    updateTabStatus(page);
    updateToolBar();
}

SuRunConsoleHost::Page* SuRunConsoleHost::pageForRun(const QString& runId) const
{
    return mPageByRun.value(runId, nullptr);
}

SuRunConsoleHost::Page* SuRunConsoleHost::pageForConsole(QWidget* widget) const
{
    return mPageByConsole.value(qobject_cast<SuRunConsole*>(widget), nullptr);
}

SuRunConsoleHost::Page* SuRunConsoleHost::currentPage() const
{
    return pageForConsole(mTabs->currentWidget());
}

int SuRunConsoleHost::currentTabIndex() const
{
    return mTabs->currentIndex();
}

void SuRunConsoleHost::createPage(const SuRunInfo& info, const QString& key)
{
    auto* console = new SuRunConsole { mTabs };
    console->setupUi(false);
    QObject::connect(console, &SuRunConsole::inputSubmitted, this, [this, console](const QString& text)
    {
        Page* target = pageForConsole(console);
        if (!target || target->isDebug || !mService)
        {
            return;
        }
        QString error;
        bool encoded = false;
        const QByteArray input =
            SuTextEncoding::encode(text + QLatin1Char('\n'), SuTextEncoding::toolEncoding(), false, &encoded, &error);
        if (!encoded)
        {
            console->append(error + QLatin1Char { '\n' });
            return;
        }
        if (!mService->writeInput(target->runId, input, &error))
        {
            console->append(error + QLatin1Char { '\n' });
        }
    });

    auto* page = new Page;
    page->console = console;
    page->info = info;
    page->runId = info.runId;
    page->reuseKey = key;
    page->title = uniqueTitle(pageTitleFor(info));
    page->active = true;
    page->state = SuRunState::Starting;

    // Pass the status icon at creation time: the tab width and close-button position are
    // measured from it. Setting it afterwards is supported now, but this avoids a relayout.
    const int index = mTabs->addTab(console, page->title, SuIcons::icon(SuIconNames::CircleFilled, RunningColor));
    mTabs->setTabToolTip(index, info.executablePath);
    mTabs->setTabDetachable(index, false);
    mPages.append(page);
    mPageByRun.insert(page->runId, page);
    mPageByConsole.insert(console, page);
    mTabs->setCurrentIndex(index);
    updateTabStatus(page);

    QString command = info.executablePath;
    if (!info.arguments.isEmpty())
    {
        command += QLatin1Char(' ') + info.arguments.join(QLatin1Char(' '));
    }
    console->append(QStringLiteral("$ %1\n[working directory: %2]\n\n").arg(command, info.workingDirectory));
}

void SuRunConsoleHost::reusePage(Page* page, const SuRunInfo& info)
{
    if (!page || !page->console)
    {
        return;
    }

    mPageByRun.remove(page->runId);
    page->info = info;
    page->runId = info.runId;
    page->reuseKey = reuseKeyFor(info);
    page->title = uniqueTitle(pageTitleFor(info), page);
    page->active = true;
    page->state = SuRunState::Starting;
    page->finishedAt = {};
    page->console->clear();
    page->console->setInputEnabled(false);
    mPageByRun.insert(page->runId, page);

    const int index = mTabs->indexOf(page->console);
    if (index >= 0)
    {
        mTabs->setTabText(index, page->title);
        mTabs->setTabToolTip(index, info.executablePath);
        mTabs->setTabDetachable(index, false);
    }
    mTabs->setCurrentIndex(index);
    updateTabStatus(page);

    QString command = info.executablePath;
    if (!info.arguments.isEmpty())
    {
        command += QLatin1Char(' ') + info.arguments.join(QLatin1Char(' '));
    }
    page->console->append(QStringLiteral("$ %1\n[working directory: %2]\n\n").arg(command, info.workingDirectory));
}

void SuRunConsoleHost::removePage(Page* page, bool terminate)
{
    if (!page)
    {
        return;
    }

    if (terminate && page->active)
    {
        if (page->isDebug)
        {
            if (mDebug)
            {
                mDebug->stopSession();
            }
        }
        else if (mService)
        {
            mService->terminate(page->runId);
        }
        emit runStopRequested(page->runId);
    }

    const int index = mTabs->indexOf(page->console);
    if (index >= 0)
    {
        mTabs->removeTab(index);
    }

    mPages.removeOne(page);
    mPageByRun.remove(page->runId);
    mPageByConsole.remove(page->console);
    if (mDebugPage == page)
    {
        mDebugPage = nullptr;
    }
    delete page->console;
    delete page;

    updateToolBar();
}

void SuRunConsoleHost::closePage(int tabIndex)
{
    if (tabIndex < 0 || tabIndex >= mTabs->count())
    {
        return;
    }

    Page* page = pageForConsole(mTabs->tabPane(tabIndex));
    if (!page)
    {
        return;
    }

    if (page->active)
    {
        QMessageBox box { QMessageBox::Warning, tr("Close Run Page"),
                          tr("The program is still running. Terminate it and close the page?"),
                          QMessageBox::Yes | QMessageBox::Cancel, this };
        box.setDefaultButton(QMessageBox::Cancel);
        if (box.exec() != QMessageBox::Yes)
        {
            return;
        }
    }

    removePage(page, true);
}

void SuRunConsoleHost::retireFinishedPages()
{
    QList<Page*> finished;
    for (Page* page : std::as_const(mPages))
    {
        if (!page->active)
        {
            finished.append(page);
        }
    }

    while (finished.size() > FinishedPageCap)
    {
        Page* oldest = nullptr;
        for (Page* page : finished)
        {
            // Prefer a page that is not on screen; only retire the current one when it is the
            // only finished candidate left.
            if (page->console == mTabs->currentWidget())
            {
                continue;
            }
            if (!oldest || page->finishedAt < oldest->finishedAt)
            {
                oldest = page;
            }
        }
        if (!oldest)
        {
            oldest = finished.first();
        }

        finished.removeOne(oldest);
        removePage(oldest, false);
    }
}

void SuRunConsoleHost::updateToolBar()
{
    Page* page = currentPage();
    const bool stoppable = page && page->active && page->state != SuRunState::Stopping;
    if (mRunAction)
    {
        mRunAction->setEnabled(page != nullptr && !mService.isNull());
    }
    if (mStopAction)
    {
        mStopAction->setEnabled(stoppable);
        mStopAction->setIcon(SuIcons::icon(SuIconNames::Stop, stoppable ? StopColor : IdleColor));
    }
    if (mClearAction)
    {
        mClearAction->setEnabled(page != nullptr);
    }
    if (mClosePageAction)
    {
        mClosePageAction->setEnabled(page != nullptr);
    }

    for (Page* candidate : std::as_const(mPages))
    {
        updateTabStatus(candidate);
    }
}

void SuRunConsoleHost::updateTabStatus(Page* page)
{
    if (!mTabs || !page || !page->console)
    {
        return;
    }

    const int index = mTabs->indexOf(page->console);
    if (index < 0)
    {
        return;
    }

    mTabs->setTabIcon(index, SuIcons::icon(SuIconNames::CircleFilled, page->active ? RunningColor : IdleColor));
}

void SuRunConsoleHost::rerunCurrentPage()
{
    Page* page = currentPage();
    if (!page)
    {
        showStatus(tr("Select a run page first."));
        return;
    }

    if (page->isDebug)
    {
        // SuDebugService rebuilds the owning project (when there is one) before relaunching,
        // so this path matches Relaunch in the Debug view instead of duplicating the gate.
        if (mDebug)
        {
            mDebug->relaunch(this);
        }
        return;
    }

    const SuRunInfo& info = page->info;
    if (info.executablePath.isEmpty() || !QFileInfo { info.executablePath }.isFile() ||
        !QFileInfo { info.executablePath }.isExecutable())
    {
        showStatus(tr("The executable no longer exists: %1").arg(info.executablePath));
        return;
    }

    // Run Again is a Run start too: build the owning project first, like the Executables view.
    auto* build = SuServices::get<SuBuildService>();
    if (!build || info.projectName.isEmpty())
    {
        startRerun(page);
        return;
    }

    const QString runId = page->runId;
    showStatus(tr("Building %1 before running again...").arg(info.projectName));
    launchGate()->buildBeforeLaunch(info.projectName, info.configurationId,
                                    [this, runId](bool success, const QString& message)
    {
        if (!success)
        {
            showStatus(message);
            return;
        }
        // The build is asynchronous; the page may have been closed or retired meanwhile.
        if (Page* current = pageForRun(runId))
        {
            startRerun(current);
        }
    });
}

SuBuildGate* SuRunConsoleHost::launchGate()
{
    if (!mLaunchGate)
    {
        mLaunchGate = new SuBuildGate { this };
    }
    mLaunchGate->setBuildService(SuServices::get<SuBuildService>());
    return mLaunchGate;
}

void SuRunConsoleHost::startRerun(Page* page)
{
    if (!page)
    {
        return;
    }

    auto* service = mService ? mService.data() : SuServices::get<SuRunService>();
    if (!service)
    {
        showStatus(tr("The run service is not available."));
        return;
    }

    const SuRunInfo& info = page->info;
    if (info.executablePath.isEmpty() || !QFileInfo { info.executablePath }.isFile() ||
        !QFileInfo { info.executablePath }.isExecutable())
    {
        showStatus(tr("The executable no longer exists: %1").arg(info.executablePath));
        return;
    }

    SuRunRequest request;
    request.projectName = info.projectName;
    request.projectDirectory = info.workingDirectory;
    request.targetName = info.targetName;
    request.executablePath = info.executablePath;
    request.configurationId = info.configurationId;
    request.configurationLabel = info.configurationLabel;
    request.workingDirectory = info.workingDirectory;
    request.arguments = info.arguments;
    request.environment = info.environment;

    QString error;
    if (service->start(request, this, &error).isEmpty())
    {
        showStatus(error.isEmpty() ? tr("The program could not be started.") : error);
    }
}

void SuRunConsoleHost::showStatus(const QString& message)
{
    if (auto* window = owningWindow())
    {
        window->statusBar()->showMessage(message, 5000);
    }
}

void SuRunConsoleHost::canClose(const std::function<void(bool)>& callback)
{
    int active = 0;
    for (Page* page : std::as_const(mPages))
    {
        if (page->active)
        {
            ++active;
        }
    }

    if (active == 0)
    {
        callback(true);
        return;
    }

    QMessageBox box { QMessageBox::Warning, tr("Close Run Console"),
                      tr("%1 running program(s) will be terminated. Close the Run console?").arg(active),
                      QMessageBox::Yes | QMessageBox::Cancel, this };
    box.setDefaultButton(QMessageBox::Cancel);
    if (box.exec() != QMessageBox::Yes)
    {
        callback(false);
        return;
    }

    for (Page* page : std::as_const(mPages))
    {
        if (!page->active)
        {
            continue;
        }
        if (page->isDebug)
        {
            if (mDebug)
            {
                mDebug->stopSession();
            }
        }
        else if (mService)
        {
            mService->terminate(page->runId);
        }
        emit runStopRequested(page->runId);
    }

    callback(true);
}

void SuRunConsoleHost::retranslateUi()
{
    QcwView::retranslateUi();
    doRetranslateUi();
}

void SuRunConsoleHost::showEvent(QShowEvent* event)
{
    QcwView::showEvent(event);
    attachService();
}

void SuRunConsoleHost::doRetranslateUi()
{
    if (mRunAction)
    {
        mRunAction->setText(tr("Run Again"));
        mRunAction->setToolTip(tr("Run Again"));
        mRunAction->setStatusTip(tr("Start the program of the current run page again"));
    }
    if (mStopAction)
    {
        mStopAction->setText(tr("Stop"));
        mStopAction->setToolTip(tr("Stop the current run"));
        mStopAction->setStatusTip(tr("Terminate the process of the selected run page"));
    }
    if (mClearAction)
    {
        mClearAction->setText(tr("Clear"));
        mClearAction->setToolTip(tr("Clear the current page"));
        mClearAction->setStatusTip(tr("Remove the selected page's output; a running process keeps running"));
    }
    if (mClosePageAction)
    {
        mClosePageAction->setText(tr("Close Page"));
        mClosePageAction->setToolTip(tr("Close Page"));
        mClosePageAction->setStatusTip(tr("Close the selected run page"));
    }
    if (mWordWrapAction)
    {
        mWordWrapAction->setText(tr("Word Wrap"));
        mWordWrapAction->setToolTip(tr("Wrap long lines at the viewport width"));
        mWordWrapAction->setStatusTip(tr("Wrap run output in the current pages"));
    }
    if (mPlaceholder)
    {
        mPlaceholder->setText(tr("No runs in this session."));
    }
    if (mTabs)
    {
        mTabs->setAccessibleName(tr("Run pages"));
    }
}

QString SuRunConsoleHost::uniqueTitle(const QString& base, const Page* except) const
{
    QSet<QString> titles;
    for (const Page* page : mPages)
    {
        if (page != except)
        {
            titles.insert(page->title);
        }
    }

    if (!titles.contains(base))
    {
        return base;
    }

    for (int suffix = 2;; ++suffix)
    {
        const QString candidate = QStringLiteral("%1 (%2)").arg(base).arg(suffix);
        if (!titles.contains(candidate))
        {
            return candidate;
        }
    }
}

QString SuRunConsoleHost::reuseKeyFor(const SuRunInfo& info)
{
    QStringList environment;
    for (auto it = info.environment.cbegin(); it != info.environment.cend(); ++it)
    {
        environment.append(it.key() + QLatin1Char('=') + it.value());
    }
    environment.sort();

    const QFileInfo executable { info.executablePath };
    const QString canonical =
        executable.canonicalFilePath().isEmpty() ? executable.absoluteFilePath() : executable.canonicalFilePath();

    QStringList fields;
    fields << info.projectName << canonical << info.configurationId << info.workingDirectory
           << info.arguments.join(QStringLiteral("\x1f")) << environment.join(QStringLiteral("\x1f"));
    return fields.join(QStringLiteral("\x1e"));
}

QString SuRunConsoleHost::pageTitleFor(const SuRunInfo& info)
{
    QString title = info.targetName.isEmpty() ? QFileInfo { info.executablePath }.completeBaseName() : info.targetName;
    if (!info.configurationLabel.isEmpty())
    {
        title += QStringLiteral(" (%1)").arg(info.configurationLabel);
    }
    return title;
}

void SuRunConsoleHost::appendResultMarker(SuRunConsole* console, const SuRunResult& result)
{
    if (!console)
    {
        return;
    }

    if (result.canceled)
    {
        console->append(QStringLiteral("\n[terminated]\n"));
    }
    else if (result.crashed)
    {
        console->append(QStringLiteral("\n[crashed, exit code %1]\n").arg(result.exitCode));
    }
    else
    {
        console->append(QStringLiteral("\n[exit code %1]\n").arg(result.exitCode));
    }

    if (!result.message.isEmpty())
    {
        console->append(result.message + QLatin1Char('\n'));
    }
}

QT_END_NAMESPACE
