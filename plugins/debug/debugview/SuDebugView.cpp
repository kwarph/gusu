// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuDebugView.h"

#include "SuDebugService.h"
#include "SuDebugSession.h"
#include "SuDebugModel.h"
#include "SuEditorService.h"
#include "SuIconNames.h"
#include "SuIcons.h"
#include "SuServices.h"
#include "SuTextEditor.h"
#include "SuToolBar.h"

#include <QcwTreeProxyModel.h>

#include <QAction>
#include <QFileInfo>
#include <QHeaderView>
#include <QItemSelectionModel>
#include <QLabel>
#include <QToolBar>
#include <QTreeView>
#include <QVBoxLayout>

QT_BEGIN_NAMESPACE

namespace
{
// The same fixed process-state colors the Run console uses for Run Again and Stop, so
// "continue" always reads green and "stop" always reads red in both themes. The idle gray keeps
// a disabled Stop visually quiet.
const QColor ContinueColor { 0x2e, 0xa0, 0x43 };
const QColor StopColor { 0xe5, 0x48, 0x4d };
const QColor IdleColor { 0x8a, 0x8a, 0x8a };

/// What the ended session was, for the status label: the program name for a launch, the PID for
/// an attach. Empty when no session was ever started in this window.
QString endedSessionLabel(const SuDebugLaunchRequest& request)
{
    if (request.mode == SuDebugLaunchRequest::Mode::Attach)
    {
        return SuDebugView::tr("PID %1").arg(request.processId);
    }
    if (!request.program.isEmpty())
    {
        return QFileInfo { request.program }.fileName();
    }
    if (!request.moduleName.isEmpty())
    {
        return request.moduleName;
    }
    return {};
}

QString endedSessionDetails(const SuDebugLaunchRequest& request)
{
    QStringList lines;
    if (request.mode == SuDebugLaunchRequest::Mode::Attach)
    {
        lines.append(SuDebugView::tr("Attached to process %1").arg(request.processId));
    }
    else if (!request.program.isEmpty())
    {
        lines.append(SuDebugView::tr("Program: %1").arg(request.program));
    }
    else if (!request.moduleName.isEmpty())
    {
        lines.append(SuDebugView::tr("Module: %1").arg(request.moduleName));
    }
    if (!request.arguments.isEmpty())
    {
        lines.append(SuDebugView::tr("Arguments: %1").arg(request.arguments.join(QLatin1Char(' '))));
    }
    if (!request.workingDirectory.isEmpty())
    {
        lines.append(SuDebugView::tr("Working directory: %1").arg(request.workingDirectory));
    }
    return lines.join(QLatin1Char('\n'));
}
} // namespace

class SuDebugViewPrivate
{
public:
    explicit SuDebugViewPrivate(SuDebugView* owner);

    void buildToolBar();
    void buildStatusWidget();
    void connectService();
    void attachSession();
    void detachSession();
    void updateActions();
    void updateStatus();
    void updateExecutionLine();
    void clearExecutionLine();
    void expandAndSelectCurrent();
    void revealCurrentFrame(bool open);
    void revealIndex(const QModelIndex& proxyIndex, bool open);
    SuDebugFrame currentFrame() const;
    QModelIndex proxyForSource(const QModelIndex& source) const;

public:
    SuDebugView* owner { nullptr };
    SuDebugService* service { nullptr };
    SuDebugSession* session { nullptr };
    SuDebugModel* model { nullptr };
    QTreeView* tree { nullptr };

    QToolBar* toolBar { nullptr };
    QAction* relaunchAction { nullptr };
    QAction* stopAction { nullptr };
    QAction* continueAction { nullptr };
    QAction* pauseAction { nullptr };
    QAction* stepOverAction { nullptr };
    QAction* stepIntoAction { nullptr };
    QAction* stepOutAction { nullptr };

    QWidget* statusWidget { nullptr };
    QLabel* statusLabel { nullptr };
    SuTextEditor* executionEditor { nullptr };

    bool starting { false };
    bool pendingReveal { false };
    bool updatingSelection { false };
};

SuDebugViewPrivate::SuDebugViewPrivate(SuDebugView* owner) :
    owner { owner }
{
}

void SuDebugViewPrivate::buildStatusWidget()
{
    statusWidget = new QWidget { owner };
    statusWidget->setObjectName(QStringLiteral("debugStatus"));
    statusWidget->hide();
    auto* statusLayout = new QHBoxLayout { statusWidget };
    statusLayout->setContentsMargins(6, 0, 6, 0);
    statusLabel = new QLabel { SuDebugView::tr("No debug session"), statusWidget };
    statusLabel->setObjectName(QStringLiteral("debugStatusLabel"));
    statusLayout->addWidget(statusLabel);
    statusLayout->addStretch(1);
}

void SuDebugViewPrivate::buildToolBar()
{
    toolBar = new SuToolBar { owner };
    toolBar->setObjectName(QStringLiteral("debugToolBar"));
    toolBar->setToolButtonStyle(Qt::ToolButtonIconOnly);
    toolBar->setMovable(false);
    toolBar->setFloatable(false);

    relaunchAction = new QAction { SuDebugView::tr("Relaunch"), owner };
    relaunchAction->setObjectName(QStringLiteral("debugRelaunch"));
    relaunchAction->setIcon(SuIcons::icon(SuIconNames::DebugRestart));
    relaunchAction->setStatusTip(SuDebugView::tr("Start the last debug configuration again"));
    QObject::connect(relaunchAction, &QAction::triggered, owner, [this]()
    {
        if (service)
        {
            service->relaunch(owner);
        }
    });
    toolBar->addAction(relaunchAction);
    owner->addAction(relaunchAction);

    toolBar->addSeparator();
    continueAction = new QAction { SuDebugView::tr("Continue"), owner };
    continueAction->setObjectName(QStringLiteral("debugContinue"));
    continueAction->setIcon(SuIcons::icon(SuIconNames::DebugContinue, ContinueColor));
    continueAction->setShortcut(QKeySequence(QStringLiteral("F5")));
    continueAction->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    QObject::connect(continueAction, &QAction::triggered, owner, [this]()
    {
        if (session)
        {
            session->resume();
        }
    });
    toolBar->addAction(continueAction);
    owner->addAction(continueAction);

    pauseAction = new QAction { SuDebugView::tr("Pause"), owner };
    pauseAction->setObjectName(QStringLiteral("debugPause"));
    pauseAction->setIcon(SuIcons::icon(SuIconNames::DebugPause));
    QObject::connect(pauseAction, &QAction::triggered, owner, [this]()
    {
        if (session)
        {
            session->pause();
        }
    });
    toolBar->addAction(pauseAction);
    owner->addAction(pauseAction);

    toolBar->addSeparator();
    stepOverAction = new QAction { SuDebugView::tr("Step Over"), owner };
    stepOverAction->setObjectName(QStringLiteral("debugStepOver"));
    stepOverAction->setIcon(SuIcons::icon(SuIconNames::StepOver));
    stepOverAction->setShortcut(QKeySequence(QStringLiteral("F10")));
    stepOverAction->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    QObject::connect(stepOverAction, &QAction::triggered, owner, [this]()
    {
        if (session)
        {
            session->stepOver();
        }
    });
    toolBar->addAction(stepOverAction);
    owner->addAction(stepOverAction);

    stepIntoAction = new QAction { SuDebugView::tr("Step Into"), owner };
    stepIntoAction->setObjectName(QStringLiteral("debugStepInto"));
    stepIntoAction->setIcon(SuIcons::icon(SuIconNames::StepInto));
    stepIntoAction->setShortcut(QKeySequence(QStringLiteral("F11")));
    stepIntoAction->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    QObject::connect(stepIntoAction, &QAction::triggered, owner, [this]()
    {
        if (session)
        {
            session->stepInto();
        }
    });
    toolBar->addAction(stepIntoAction);
    owner->addAction(stepIntoAction);

    stepOutAction = new QAction { SuDebugView::tr("Step Out"), owner };
    stepOutAction->setObjectName(QStringLiteral("debugStepOut"));
    stepOutAction->setIcon(SuIcons::icon(SuIconNames::StepOut));
    stepOutAction->setShortcut(QKeySequence(QStringLiteral("Shift+F11")));
    stepOutAction->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    QObject::connect(stepOutAction, &QAction::triggered, owner, [this]()
    {
        if (session)
        {
            session->stepOut();
        }
    });
    toolBar->addAction(stepOutAction);
    owner->addAction(stepOutAction);

    toolBar->addSeparator();
    stopAction = new QAction { SuDebugView::tr("Stop"), owner };
    stopAction->setObjectName(QStringLiteral("debugStop"));
    stopAction->setIcon(SuIcons::icon(SuIconNames::Stop, StopColor));
    stopAction->setShortcut(QKeySequence(QStringLiteral("Shift+F5")));
    stopAction->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    QObject::connect(stopAction, &QAction::triggered, owner, [this]()
    {
        if (service)
        {
            service->stopSession();
        }
    });
    toolBar->addAction(stopAction);
    owner->addAction(stopAction);

    updateActions();
}

void SuDebugViewPrivate::connectService()
{
    service = SuServices::get<SuDebugService>();
    if (!service)
    {
        statusLabel->setText(SuDebugView::tr("The debug service is unavailable."));
        return;
    }

    QObject::connect(service, &SuDebugService::sessionStarting, owner, [this]()
    {
        starting = true;
        updateActions();
        updateStatus();
    });
    QObject::connect(service, &SuDebugService::sessionStarted, owner, [this]()
    {
        starting = false;
        attachSession();
        updateActions();
        updateStatus();
    });
    QObject::connect(service, &SuDebugService::sessionEnded, owner, [this]()
    {
        starting = false;
        clearExecutionLine();
        detachSession();
        updateActions();
        updateStatus();
    });
    QObject::connect(service, &SuDebugService::stopped, owner, [this](const QString&)
    {
        updateActions();
        updateStatus();
    });
    QObject::connect(service, &SuDebugService::continued, owner, [this]()
    {
        updateActions();
        updateStatus();
    });
    QObject::connect(service, &SuDebugService::errorOccurred, owner, [this](const QString& message)
    {
        if (starting)
        {
            starting = false;
            updateActions();
        }
        statusLabel->setText(SuDebugView::tr("Error: %1").arg(message));
    });
    QObject::connect(service, &SuDebugService::activeChanged, owner, [this](bool)
    {
        updateActions();
        updateStatus();
    });

    if (service->isActive())
    {
        if (service->session())
        {
            attachSession();
        }
        else
        {
            starting = true;
        }
    }
    updateActions();
    updateStatus();
}

void SuDebugViewPrivate::attachSession()
{
    if (!service)
    {
        return;
    }
    SuDebugSession* next = service->session();
    if (!next || next == session)
    {
        return;
    }
    session = next;
    model->setSession(session);

    QObject::connect(session, &SuDebugSession::threadsChanged, owner, [this]()
    {
        expandAndSelectCurrent();
        updateStatus();
    });
    QObject::connect(session, &SuDebugSession::framesChanged, owner, [this](int threadId)
    {
        if (!session || threadId != session->currentThreadId())
        {
            return;
        }
        expandAndSelectCurrent();
        if (pendingReveal)
        {
            // The stop clears the stack cache and announces framesChanged() before the adapter
            // answers stackTrace; keep the reveal pending until the frames are actually there.
            if (session->hasFramesForThread(threadId))
            {
                pendingReveal = false;
                revealCurrentFrame(true);
            }
            return;
        }
        updateExecutionLine();
    });
    QObject::connect(session, &SuDebugSession::stopped, owner, [this](const QString&)
    {
        pendingReveal = true;
        updateActions();
        updateStatus();
    });
    QObject::connect(session, &SuDebugSession::continued, owner, [this]()
    {
        pendingReveal = false;
        clearExecutionLine();
        updateActions();
        updateStatus();
    });
    QObject::connect(session, &SuDebugSession::errorOccurred, owner, [this](const QString& message)
    {
        statusLabel->setText(SuDebugView::tr("Error: %1").arg(message));
    });

    // A view built while a session is already stopped (for example a perspective opened during
    // the session) shows the current frame immediately. When the stack is still in flight the
    // reveal stays pending and framesChanged() finishes it.
    pendingReveal = session->isStopped();
    expandAndSelectCurrent();
    if (pendingReveal && session->isStopped() && !session->frames().isEmpty())
    {
        pendingReveal = false;
        revealCurrentFrame(true);
    }
    updateStatus();
}

void SuDebugViewPrivate::detachSession()
{
    session = nullptr;
    pendingReveal = false;
    // Keep the last threads/frames as a dimmed snapshot so the view still shows what the
    // session was; the next attachSession() rebuilds it.
    if (model)
    {
        model->finishSession();
    }
    updatingSelection = false;
}

void SuDebugViewPrivate::updateActions()
{
    const bool active = service && service->isActive();
    const bool stopped = active && session && session->isStopped();
    const bool hasConfiguration = service && (!service->lastRequest().program.trimmed().isEmpty() ||
                                              !service->lastRequest().moduleName.trimmed().isEmpty());

    relaunchAction->setEnabled(hasConfiguration && !starting);
    stopAction->setEnabled(active || starting);
    stopAction->setIcon(SuIcons::icon(SuIconNames::Stop, active ? StopColor : IdleColor));
    // Green only while a debuggee exists; gray (and disabled) between sessions.
    continueAction->setEnabled(stopped);
    continueAction->setIcon(SuIcons::icon(SuIconNames::DebugContinue, active ? ContinueColor : IdleColor));
    pauseAction->setEnabled(active && !stopped && !starting);
    stepOverAction->setEnabled(stopped);
    stepIntoAction->setEnabled(stopped);
    stepOutAction->setEnabled(stopped);
}

void SuDebugViewPrivate::updateStatus()
{
    if (starting)
    {
        statusLabel->setText(SuDebugView::tr("Starting debugger..."));
        statusLabel->setToolTip(SuDebugView::tr("Waiting for the debug adapter to initialize. LLDB may load symbols "
                                                "for a few seconds before the first stop."));
        return;
    }
    if (!service || !service->isActive())
    {
        const SuDebugLaunchRequest request = service ? service->lastRequest() : SuDebugLaunchRequest {};
        const QString ended = endedSessionLabel(request);
        if (model && model->isFinished() && !ended.isEmpty())
        {
            statusLabel->setText(SuDebugView::tr("Session ended: %1").arg(ended));
            statusLabel->setToolTip(endedSessionDetails(request));
        }
        else
        {
            statusLabel->setText(SuDebugView::tr("No debug session"));
            statusLabel->setToolTip({});
        }
        return;
    }
    statusLabel->setToolTip({});
    if (session && session->isStopped())
    {
        const QString reason = session->stopReason();
        if (reason == QStringLiteral("breakpoint"))
        {
            statusLabel->setText(SuDebugView::tr("Stopped at breakpoint"));
        }
        else if (reason == QStringLiteral("entry") || reason.isEmpty() || reason == QStringLiteral("stopped"))
        {
            statusLabel->setText(SuDebugView::tr("Stopped at entry"));
        }
        else
        {
            statusLabel->setText(SuDebugView::tr("Stopped: %1").arg(reason));
        }
    }
    else
    {
        statusLabel->setText(SuDebugView::tr("Running"));
    }
}

SuDebugFrame SuDebugViewPrivate::currentFrame() const
{
    if (!session)
    {
        return {};
    }
    const QList<SuDebugFrame> frames = session->frames();
    for (const SuDebugFrame& frame : frames)
    {
        if (frame.id == session->currentFrameId())
        {
            return frame;
        }
    }
    return frames.isEmpty() ? SuDebugFrame {} : frames.first();
}

QModelIndex SuDebugViewPrivate::proxyForSource(const QModelIndex& source) const
{
    if (!source.isValid())
    {
        return {};
    }
    auto* proxy = owner->treeProxy();
    return proxy ? proxy->mapFromSource(source) : QModelIndex {};
}

void SuDebugViewPrivate::expandAndSelectCurrent()
{
    if (!session || !tree)
    {
        return;
    }
    const QModelIndex threadProxy = proxyForSource(model->indexForThread(session->currentThreadId()));
    if (threadProxy.isValid())
    {
        tree->expand(threadProxy);
    }
    const QModelIndex frameProxy = proxyForSource(model->indexForFrame(session->currentFrameId()));
    if (frameProxy.isValid())
    {
        updatingSelection = true;
        tree->setCurrentIndex(frameProxy);
        tree->scrollTo(frameProxy, QAbstractItemView::PositionAtCenter);
        updatingSelection = false;
    }
}

void SuDebugViewPrivate::revealIndex(const QModelIndex& proxyIndex, bool open)
{
    if (!proxyIndex.isValid())
    {
        return;
    }
    const QString path = proxyIndex.data(SuDebugModel::PathRole).toString();
    const int line = proxyIndex.data(SuDebugModel::LineRole).toInt();
    const int column = qMax(1, proxyIndex.data(SuDebugModel::ColumnRole).toInt());
    if (path.isEmpty() || line <= 0)
    {
        return;
    }
    if (open && QFileInfo { path }.isFile())
    {
        if (auto* editors = SuServices::get<SuEditorService>())
        {
            editors->openFileAt(owner, path, line, column, true);
        }
    }
    updateExecutionLine();
}

void SuDebugViewPrivate::revealCurrentFrame(bool open)
{
    const QModelIndex source = model->indexForFrame(session ? session->currentFrameId() : -1);
    if (source.isValid())
    {
        revealIndex(proxyForSource(source), open);
        return;
    }
    const SuDebugFrame frame = currentFrame();
    if (frame.path.isEmpty() || frame.line <= 0)
    {
        return;
    }
    if (open && QFileInfo { frame.path }.isFile())
    {
        if (auto* editors = SuServices::get<SuEditorService>())
        {
            editors->openFileAt(owner, frame.path, frame.line, qMax(1, frame.column), true);
        }
    }
    updateExecutionLine();
}

void SuDebugViewPrivate::updateExecutionLine()
{
    if (!session || !session->isStopped() || session->frames().isEmpty())
    {
        clearExecutionLine();
        return;
    }

    const SuDebugFrame frame = currentFrame();
    if (frame.path.isEmpty() || frame.line <= 0)
    {
        clearExecutionLine();
        return;
    }

    auto* editors = SuServices::get<SuEditorService>();
    auto* editor = editors ? qobject_cast<SuTextEditor*>(editors->editorForFile(frame.path)) : nullptr;
    if (!editor)
    {
        clearExecutionLine();
        return;
    }
    if (executionEditor == editor)
    {
        editor->setDebugExecutionLine(frame.line);
        return;
    }
    clearExecutionLine();
    editor->setDebugExecutionLine(frame.line);
    executionEditor = editor;
    QObject::connect(editor, &QObject::destroyed, owner, [this]()
    {
        executionEditor = nullptr;
    });
}

void SuDebugViewPrivate::clearExecutionLine()
{
    if (executionEditor)
    {
        executionEditor->clearDebugExecutionLine();
        executionEditor = nullptr;
    }
}

SuDebugView::SuDebugView(QWidget* parent) :
    SuTreeView { parent }, impl { new SuDebugViewPrivate { this } }
{
    impl->buildToolBar();
    impl->buildStatusWidget();
}

SuDebugView::~SuDebugView()
{
    delete impl;
    impl = nullptr;
}

QToolBar* SuDebugView::topRightToolBar() const
{
    return impl->toolBar;
}

QWidget* SuDebugView::statusBarWidget() const
{
    return impl->statusWidget;
}

QTreeView* SuDebugView::treeView() const
{
    return internalView();
}

SuDebugModel* SuDebugView::threadsModel() const
{
    return qobject_cast<SuDebugModel*>(sourceModel());
}

QcwTreeProxyModel* SuDebugView::treeProxy() const
{
    return proxyModel();
}

bool SuDebugView::postSetupUi()
{
    auto* view = internalView();
    impl->model = qobject_cast<SuDebugModel*>(sourceModel());
    if (!view || !impl->model)
    {
        return false;
    }
    impl->tree = view;

    view->setObjectName(QStringLiteral("debugThreads"));
    view->setRootIsDecorated(true);
    view->setUniformRowHeights(true);
    view->setAllColumnsShowFocus(true);
    view->setEditTriggers(QAbstractItemView::NoEditTriggers);
    view->setSelectionBehavior(QAbstractItemView::SelectRows);
    view->setExpandsOnDoubleClick(false);
    view->setFrameShape(QFrame::NoFrame);
    view->setHeaderHidden(true);
    view->header()->setStretchLastSection(true);

    connect(view->selectionModel(), &QItemSelectionModel::currentChanged, this,
            [this](const QModelIndex& current, const QModelIndex&)
    {
        if (impl->updatingSelection || !impl->session || !current.isValid())
        {
            return;
        }
        const int kind = current.data(SuDebugModel::KindRole).toInt();
        if (kind == static_cast<int>(SuDebugModel::Kind::Frame))
        {
            const int frameId = current.data(SuDebugModel::FrameIdRole).toInt();
            if (frameId >= 0)
            {
                impl->session->selectFrame(frameId);
                impl->updateExecutionLine();
            }
        }
        else if (kind == static_cast<int>(SuDebugModel::Kind::Thread))
        {
            const int threadId = current.data(SuDebugModel::ThreadIdRole).toInt();
            if (threadId > 0)
            {
                impl->session->selectThread(threadId);
            }
        }
    });

    connect(view, &QTreeView::doubleClicked, this, [this](const QModelIndex& index)
    {
        if (!impl->session || !index.isValid())
        {
            return;
        }
        const int kind = index.data(SuDebugModel::KindRole).toInt();
        if (kind == static_cast<int>(SuDebugModel::Kind::Thread))
        {
            impl->tree->setExpanded(index, !impl->tree->isExpanded(index));
            return;
        }
        if (kind == static_cast<int>(SuDebugModel::Kind::Frame))
        {
            impl->session->selectFrame(index.data(SuDebugModel::FrameIdRole).toInt());
            impl->revealIndex(index, true);
        }
    });

    connect(view, &QTreeView::expanded, this, [this](const QModelIndex& index)
    {
        if (!impl->session || !index.isValid())
        {
            return;
        }
        if (index.data(SuDebugModel::KindRole).toInt() != static_cast<int>(SuDebugModel::Kind::Thread))
        {
            return;
        }
        const int threadId = index.data(SuDebugModel::ThreadIdRole).toInt();
        if (threadId > 0 && !impl->session->hasFramesForThread(threadId))
        {
            impl->session->requestFrames(threadId);
        }
    });

    impl->connectService();
    impl->updateActions();
    impl->updateStatus();
    return true;
}

void SuDebugView::retranslateUi()
{
    SuTreeView::retranslateUi();
    if (!impl)
    {
        return;
    }
    impl->relaunchAction->setText(tr("Relaunch"));
    impl->relaunchAction->setToolTip(tr("Relaunch the last debug configuration"));
    impl->relaunchAction->setStatusTip(tr("Start the last debug configuration again"));
    impl->stopAction->setText(tr("Stop"));
    impl->stopAction->setToolTip(tr("Stop the debug session (Shift+F5)"));
    impl->continueAction->setText(tr("Continue"));
    impl->continueAction->setToolTip(tr("Continue (F5)"));
    impl->pauseAction->setText(tr("Pause"));
    impl->pauseAction->setToolTip(tr("Pause the debuggee"));
    impl->stepOverAction->setText(tr("Step Over"));
    impl->stepOverAction->setToolTip(tr("Step over (F10)"));
    impl->stepIntoAction->setText(tr("Step Into"));
    impl->stepIntoAction->setToolTip(tr("Step into (F11)"));
    impl->stepOutAction->setText(tr("Step Out"));
    impl->stepOutAction->setToolTip(tr("Step out (Shift+F11)"));
    impl->toolBar->setAccessibleName(tr("Debug toolbar"));
    impl->statusWidget->setAccessibleName(tr("Debug status"));

    setWindowTitle(tr("Debug"));
    setAccessibleName(tr("Debug"));
    setAccessibleDescription(tr("Threads and call stacks of the debug session."));
}

QT_END_NAMESPACE
