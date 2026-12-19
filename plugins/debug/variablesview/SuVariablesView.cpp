// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuLanguageIds.h"
#include "SuVariablesView.h"

#include "SuDebugSession.h"
#include "SuDebugService.h"
#include "SuVariablesModel.h"
#include "SuEditor.h"
#include "SuEditorService.h"
#include "SuLanguageService.h"
#include "SuServices.h"

#include <QcwTreeProxyModel.h>

#include <QAbstractItemModel>
#include <QFileInfo>
#include <QHeaderView>
#include <QRegularExpression>
#include <QTimer>
#include <QTreeView>

#include <utility>

QT_BEGIN_NAMESPACE

namespace
{
SuDebugFrame currentFrame(const SuDebugSession* session)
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
} // namespace

SuVariablesView::SuVariablesView(QWidget* parent) :
    SuTreeView { parent }
{
}

SuVariablesView::~SuVariablesView() = default;

QTreeView* SuVariablesView::treeView() const
{
    return internalView();
}

SuVariablesModel* SuVariablesView::variablesModel() const
{
    return mModel;
}

bool SuVariablesView::postSetupUi()
{
    mModel = qobject_cast<SuVariablesModel*>(sourceModel());
    auto* view = internalView();
    if (!mModel || !view)
    {
        return false;
    }

    view->setObjectName(QStringLiteral("debugVariablesTree"));
    view->setRootIsDecorated(true);
    view->setUniformRowHeights(true);
    view->setAllColumnsShowFocus(true);
    view->setEditTriggers(QAbstractItemView::NoEditTriggers);
    view->setSelectionBehavior(QAbstractItemView::SelectRows);
    view->setExpandsOnDoubleClick(false);
    view->setFrameShape(QFrame::NoFrame);
    view->header()->setStretchLastSection(true);
    view->header()->setHighlightSections(false);
    view->setColumnWidth(0, 130);
    view->setColumnWidth(1, 150);

    connect(view, &QTreeView::activated, this, [this](const QModelIndex&)
    {
        openCurrentRow();
    });
    connect(view, &QTreeView::expanded, this, [this](const QModelIndex& index)
    {
        requestChildren(index);
    });
    connectExpansionTracking();

    attachService();
    return true;
}

void SuVariablesView::attachService()
{
    auto* service = SuServices::get<SuDebugService>();
    if (!service)
    {
        return;
    }

    // The service is Eager and usually ready before the view; the session may already be
    // running when a perspective is first built during a debug session.
    if (service->isActive())
    {
        attachSession();
    }

    connect(service, &SuDebugService::sessionStarted, this, [this]()
    {
        attachSession();
    });
    connect(service, &SuDebugService::sessionEnded, this, [this]()
    {
        QObject::disconnect(mScopesConnection);
        QObject::disconnect(mFramesConnection);
        mSession = nullptr;
        resetExpansionState();
        mModel->setSession(nullptr);
    });
    connect(service, &SuDebugService::activeChanged, this, [this](bool active)
    {
        if (!active && mSession)
        {
            QObject::disconnect(mScopesConnection);
            QObject::disconnect(mFramesConnection);
            mSession = nullptr;
            resetExpansionState();
            mModel->setSession(nullptr);
        }
    });
}

void SuVariablesView::attachSession()
{
    auto* service = SuServices::get<SuDebugService>();
    SuDebugSession* session = service ? service->session() : nullptr;
    if (session == mSession)
    {
        return;
    }

    QObject::disconnect(mScopesConnection);
    QObject::disconnect(mFramesConnection);
    resetExpansionState();
    mSession = session;
    mModel->setSession(session);
    if (mSession)
    {
        mScopesConnection = connect(mSession, &SuDebugSession::scopesChanged, this, [this]()
        {
            updateFrameKey();
            scheduleRestoreExpansion();
        });
        mFramesConnection = connect(mSession, &SuDebugSession::framesChanged, this, [this](int threadId)
        {
            Q_UNUSED(threadId)
            updateFrameKey();
        });
    }
    connectLanguageService();
}

void SuVariablesView::connectExpansionTracking()
{
    auto* view = internalView();
    if (!view || !mModel)
    {
        return;
    }

    connect(view, &QTreeView::expanded, this, &SuVariablesView::trackExpanded);
    connect(view, &QTreeView::collapsed, this, &SuVariablesView::trackCollapsed);
    connect(mModel, &SuVariablesModel::aboutToRebuild, this, [this]()
    {
        mRestoringExpansion = true;
    });
    connect(mModel, &SuVariablesModel::rebuilt, this, [this]()
    {
        mRestoringExpansion = false;
        scheduleRestoreExpansion();
    });
    // Children are fetched lazily: after each batch of rows arrives, retry the paths whose next
    // segment was not present yet.
    connect(mModel, &QAbstractItemModel::rowsInserted, this,
            [this](const QModelIndex&, int, int)
    {
        scheduleRestoreExpansion();
    });
}

void SuVariablesView::trackExpanded(const QModelIndex& index)
{
    if (mRestoringExpansion || !index.isValid())
    {
        return;
    }
    mExpandedPaths.insert(encodePath(pathForIndex(index)));
}

void SuVariablesView::trackCollapsed(const QModelIndex& index)
{
    if (mRestoringExpansion || !index.isValid())
    {
        return;
    }
    const QString path = encodePath(pathForIndex(index));
    mExpandedPaths.remove(path);
    const QString prefix = path + QChar(0x1f);
    for (auto it = mExpandedPaths.begin(); it != mExpandedPaths.end();)
    {
        if (it->startsWith(prefix))
        {
            it = mExpandedPaths.erase(it);
        }
        else
        {
            ++it;
        }
    }
}

void SuVariablesView::scheduleRestoreExpansion()
{
    if (mRestoreScheduled || mExpandedPaths.isEmpty())
    {
        return;
    }
    mRestoreScheduled = true;
    QTimer::singleShot(0, this, [this]()
    {
        mRestoreScheduled = false;
        restoreExpansion();
    });
}

void SuVariablesView::restoreExpansion()
{
    auto* view = internalView();
    auto* proxy = proxyModel();
    if (!view || !proxy || mExpandedPaths.isEmpty())
    {
        return;
    }

    // Expanding a row asks the session for its children; the rows appear asynchronously and
    // rowsInserted calls this again. Never mutate mExpandedPaths here: the set is the user's
    // state, not the current (possibly partial) view state.
    const QSet<QString> paths = mExpandedPaths;
    const bool wasRestoring = mRestoringExpansion;
    mRestoringExpansion = true;
    for (const QString& encoded : paths)
    {
        QModelIndex parent;
        const QStringList path = decodePath(encoded);
        for (const QString& label : path)
        {
            QModelIndex next;
            for (int row = 0; row < proxy->rowCount(parent); ++row)
            {
                const QModelIndex candidate = proxy->index(row, 0, parent);
                if (candidate.data(Qt::DisplayRole).toString() == label)
                {
                    next = candidate;
                    break;
                }
            }
            if (!next.isValid())
            {
                // The parent's variables have not arrived yet; rowsInserted retries.
                break;
            }
            if (!view->isExpanded(next))
            {
                view->expand(next);
            }
            // Even an already-expanded row may have a fresh placeholder after a stop (its
            // reference changed); requestChildren() is a no-op when the new list is cached.
            requestChildren(next);
            parent = next;
        }
    }
    mRestoringExpansion = wasRestoring;
}

void SuVariablesView::updateFrameKey()
{
    if (!mSession || mSession->currentFrameId() < 0)
    {
        return;
    }
    const SuDebugFrame frame = currentFrame(mSession);
    if (frame.name.isEmpty() && frame.path.isEmpty())
    {
        return;
    }

    // Keep rows expanded while stepping through the same function (a loop iteration keeps the
    // name and path), and start folded when the execution moves to another frame/function.
    const QString key =
        QStringLiteral("%1|%2|%3").arg(mSession->currentThreadId()).arg(frame.name, frame.path);
    if (!mFrameKey.isEmpty() && key != mFrameKey)
    {
        mExpandedPaths.clear();
    }
    mFrameKey = key;
}

void SuVariablesView::resetExpansionState()
{
    mExpandedPaths.clear();
    mFrameKey.clear();
    mRestoringExpansion = false;
}

QStringList SuVariablesView::pathForIndex(const QModelIndex& index) const
{
    QStringList path;
    for (QModelIndex current = index; current.isValid(); current = current.parent())
    {
        path.prepend(current.data(Qt::DisplayRole).toString());
    }
    return path;
}

QString SuVariablesView::encodePath(const QStringList& path)
{
    return path.join(QChar(0x1f));
}

QStringList SuVariablesView::decodePath(const QString& path)
{
    return path.split(QChar(0x1f));
}

void SuVariablesView::requestChildren(const QModelIndex& index)
{
    if (!mSession || !index.isValid())
    {
        return;
    }
    const int reference = index.data(SuVariablesModel::ReferenceRole).toInt();
    if (reference > 0 && !mSession->hasVariables(reference))
    {
        mSession->requestVariables(reference);
    }
}

void SuVariablesView::connectLanguageService()
{
    if (mLanguageConnected)
    {
        return;
    }
    // C/C++ debugging is the only debugger that reaches this view today; the Rust IDE profile
    // will pick the service from the debug session's language instead.
    auto* language = SuServices::get<SuLanguageService>(QString { SuLanguageIds::Cpp });
    if (!language)
    {
        return;
    }
    mLanguageConnected = true;
    connect(language, &SuLanguageService::definitionReady, this,
            [this](quint64 token, const QList<SuLocation>& locations)
    {
        if (!mPendingDefinitions.remove(token) || locations.isEmpty())
        {
            return;
        }
        const SuLocation location = locations.first();
        if (auto* editors = SuServices::get<SuEditorService>())
        {
            editors->openFileAt(this, location.path, location.range.start.line + 1, location.range.start.character + 1,
                                true);
        }
    });
}

void SuVariablesView::openCurrentRow()
{
    const QModelIndex index = internalView() ? internalView()->currentIndex() : QModelIndex();
    if (!index.isValid() || !mSession || !mSession->isStopped())
    {
        return;
    }
    const SuDebugFrame frame = currentFrame(mSession);
    if (frame.path.isEmpty() || !QFileInfo { frame.path }.isFile())
    {
        return;
    }

    auto* editors = SuServices::get<SuEditorService>();
    if (!editors)
    {
        return;
    }

    // Stay on the stopped line first: that is the documented fallback, and it also makes the
    // editor the current view before the (asynchronous) declaration request comes back.
    const int line = qMax(1, frame.line);
    const int column = qMax(1, frame.column);
    SuEditor* editor = editors->openFileAt(this, frame.path, line, column, true);
    if (!editor)
    {
        return;
    }

    const QString name = index.data(SuVariablesModel::NameRole).toString();
    if (name.isEmpty())
    {
        return;
    }
    const QStringList lines = editor->text().split(QLatin1Char { '\n' });
    if (line - 1 >= lines.size())
    {
        return;
    }
    const QRegularExpression pattern { QStringLiteral("\\b%1\\b").arg(QRegularExpression::escape(name)) };
    const QRegularExpressionMatch match = pattern.match(lines.at(line - 1));
    if (!match.hasMatch())
    {
        return;
    }
    requestDeclaration(frame.path, line, match.capturedStart() + 1);
}

void SuVariablesView::requestDeclaration(const QString& path, int line, int column)
{
    connectLanguageService();
    // C/C++ debugging is the only debugger that reaches this view today; the Rust IDE profile
    // will pick the service from the debug session's language instead.
    auto* language = SuServices::get<SuLanguageService>(QString { SuLanguageIds::Cpp });
    if (!language || !language->isAvailable())
    {
        return;
    }
    const quint64 token = language->requestDefinition(path, SuTextPosition { line - 1, column - 1 });
    if (token != 0)
    {
        mPendingDefinitions.insert(token);
    }
}

void SuVariablesView::retranslateUi()
{
    SuTreeView::retranslateUi();
    setWindowTitle(tr("Variables"));
    setAccessibleName(tr("Variables"));
    setAccessibleDescription(tr("Locals and arguments of the selected stack frame."));
}

QT_END_NAMESPACE
