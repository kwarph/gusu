// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuDebugModel.h"

#include "SuDebugSession.h"
#include "SuIconNames.h"
#include "SuIcons.h"

#include <QcwTreeItem.h>

#include <QFileInfo>
#include <QFont>
#include <QGuiApplication>
#include <QPalette>

namespace
{
class SuDebugThreadsItem : public QcwTreeItem
{
public:
    using QcwTreeItem::QcwTreeItem;

    SuDebugModel::Kind kind { SuDebugModel::Kind::Thread };
    int threadId { 0 };
    int frameId { 0 };
    QString name;
    QString path;
    int line { 0 };
    int column { 0 };
};
} // namespace

QT_BEGIN_NAMESPACE

SuDebugModel::SuDebugModel(QObject* parent) :
    QcwTreeModel { parent }, mColumns { tr("Debug") }
{
}

SuDebugModel::~SuDebugModel() = default;

QcwTreeItem* SuDebugModel::createItem() const
{
    return new SuDebugThreadsItem;
}

const QStringList& SuDebugModel::columnLabels() const
{
    return mColumns;
}

void SuDebugModel::clearExtraData()
{
    // The session pointer and its connections outlive clearData(); only the rows are dropped.
}

void SuDebugModel::setSession(SuDebugSession* session)
{
    // A finished snapshot keeps mSession == nullptr; only calling setSession(nullptr) on it
    // should clear the retained rows, so the early return must include the finished state.
    if (mSession == session && !mFinished)
    {
        return;
    }
    for (const QMetaObject::Connection& connection : mConnections)
    {
        QObject::disconnect(connection);
    }
    mConnections.clear();

    mSession = session;
    mFinished = false;
    // A new session starts empty (threads arrive asynchronously); drop any finished snapshot
    // from the previous one before wiring the new session.
    clearData();
    if (mSession)
    {
        mConnections.push_back(QObject::connect(mSession, &SuDebugSession::threadsChanged, this, [this]()
        {
            rebuild();
        }));
        mConnections.push_back(QObject::connect(mSession, &SuDebugSession::continued, this, [this]()
        {
            // SuDebugSession clears its caches on continue before emitting continued(); the
            // empty threadsChanged() deliberately keeps the rows (see rebuild()), so drop them
            // here to clear the tree while the debuggee runs.
            clearData();
        }));
        mConnections.push_back(QObject::connect(mSession, &SuDebugSession::framesChanged, this, [this](int threadId)
        {
            if (threadId == 0)
            {
                rebuild();
                return;
            }
            const QModelIndex thread = indexForThread(threadId);
            if (thread.isValid())
            {
                populateThread(itemForIndex(thread));
            }
        }));
    }
    rebuild();
}

SuDebugSession* SuDebugModel::session() const
{
    return mSession;
}

void SuDebugModel::finishSession()
{
    if (!mSession)
    {
        return;
    }
    for (const QMetaObject::Connection& connection : mConnections)
    {
        QObject::disconnect(connection);
    }
    mConnections.clear();
    mSession = nullptr;
    mFinished = true;

    // Drop stack placeholders: a thread whose frames never arrived must not keep showing
    // "Loading..." in the finished snapshot.
    for (int row = rootItem()->childCount() - 1; row >= 0; --row)
    {
        QcwTreeItem* thread = rootItem()->childAt(row);
        const QModelIndex threadIndex = indexFromItem(thread);
        for (int child = thread->childCount() - 1; child >= 0; --child)
        {
            const auto* item = static_cast<const SuDebugThreadsItem*>(thread->childAt(child));
            if (item && item->kind == Kind::Placeholder)
            {
                removeRows(child, 1, threadIndex);
            }
        }
    }

    // Repaint every retained row (threads and their frames) so it reads as history.
    const auto announce = [this](auto&& self, QcwTreeItem* parent) -> void
    {
        for (int row = 0; row < parent->childCount(); ++row)
        {
            QcwTreeItem* child = parent->childAt(row);
            const QModelIndex childIndex = indexFromItem(child);
            if (childIndex.isValid())
            {
                emit dataChanged(childIndex, childIndex, { Qt::ForegroundRole });
            }
            self(self, child);
        }
    };
    announce(announce, rootItem());
}

bool SuDebugModel::isFinished() const
{
    return mFinished;
}

void SuDebugModel::rebuild()
{
    if (!mSession)
    {
        clearData();
        return;
    }

    const QList<SuDebugThread> threads = mSession->threads();
    if (threads.isEmpty())
    {
        // SuDebugSession clears its caches both on continue and when the session ends, and
        // announces an empty thread list in both cases. A stop with no threads is empty; a
        // running session's rows are dropped by the continued() handler above. At session end
        // no continued() follows, so the rows stay for the view's finished snapshot.
        if (mSession->isStopped())
        {
            clearData();
        }
        return;
    }

    if (rootItem()->childCount() > 0)
    {
        clearData();
    }

    beginInsertRows(QModelIndex(), 0, threads.size() - 1);
    for (const SuDebugThread& thread : threads)
    {
        auto* item = new SuDebugThreadsItem;
        item->kind = Kind::Thread;
        item->threadId = thread.id;
        item->name = thread.name;
        rootItem()->addChild(item);
    }
    endInsertRows();

    for (int row = 0; row < rootItem()->childCount(); ++row)
    {
        populateThread(rootItem()->childAt(row));
    }
}

void SuDebugModel::populateThread(QcwTreeItem* thread)
{
    auto* item = static_cast<SuDebugThreadsItem*>(thread);
    if (!item || item->kind != Kind::Thread || !mSession)
    {
        return;
    }
    const QModelIndex threadIndex = indexFromItem(item);
    if (item->childCount() > 0)
    {
        removeRows(0, item->childCount(), threadIndex);
    }

    if (mSession->hasFramesForThread(item->threadId))
    {
        const QList<SuDebugFrame> frames = mSession->framesForThread(item->threadId);
        if (frames.isEmpty())
        {
            return;
        }
        beginInsertRows(threadIndex, 0, frames.size() - 1);
        for (const SuDebugFrame& frame : frames)
        {
            auto* frameItem = new SuDebugThreadsItem;
            frameItem->kind = Kind::Frame;
            frameItem->threadId = item->threadId;
            frameItem->frameId = frame.id;
            frameItem->name = frame.name;
            frameItem->path = frame.path;
            frameItem->line = frame.line;
            frameItem->column = frame.column;
            item->addChild(frameItem);
        }
        endInsertRows();
        return;
    }

    if (mSession->isStopped())
    {
        // Expander for a stack that has not been requested yet; the view requests it on expand.
        auto* placeholder = new SuDebugThreadsItem;
        placeholder->kind = Kind::Placeholder;
        beginInsertRows(threadIndex, 0, 0);
        item->addChild(placeholder);
        endInsertRows();
    }
}

QVariant SuDebugModel::data(const QModelIndex& index, int role) const
{
    if (!index.isValid() || index.column() != 0)
    {
        return {};
    }
    const auto* item = static_cast<const SuDebugThreadsItem*>(itemForIndex(index));
    if (!item)
    {
        return {};
    }

    switch (role)
    {
    case KindRole:
        return static_cast<int>(item->kind);
    case ThreadIdRole:
        return item->threadId;
    case FrameIdRole:
        return item->frameId;
    case PathRole:
        return item->path;
    case LineRole:
        return item->line;
    case ColumnRole:
        return item->column;

    case Qt::ForegroundRole:
        if (mFinished)
        {
            return QGuiApplication::palette().color(QPalette::Disabled, QPalette::Text);
        }
        return {};

    case Qt::DisplayRole:
        switch (item->kind)
        {
        case Kind::Thread:
            return item->name.isEmpty() ? tr("Thread #%1").arg(item->threadId) : item->name;
        case Kind::Frame:
            if (item->path.isEmpty())
            {
                return item->name;
            }
            return tr("%1  %2:%3").arg(item->name, QFileInfo { item->path }.fileName()).arg(item->line);
        case Kind::Placeholder:
            return tr("Loading...");
        }
        return {};

    case Qt::DecorationRole:
        switch (item->kind)
        {
        case Kind::Thread:
            return SuIcons::icon(SuIconNames::Debug);
        case Kind::Frame:
            return SuIcons::icon(SuIconNames::StackFrame);
        case Kind::Placeholder:
            return {};
        }
        return {};

    case Qt::ToolTipRole:
        if (item->kind == Kind::Frame && !item->path.isEmpty())
        {
            return QStringLiteral("%1:%2").arg(item->path).arg(item->line);
        }
        if (item->kind == Kind::Thread)
        {
            return tr("Thread #%1").arg(item->threadId);
        }
        return {};

    case Qt::FontRole:
        if (item->kind == Kind::Frame && mSession && item->frameId == mSession->currentFrameId())
        {
            QFont font;
            font.setBold(true);
            return font;
        }
        return {};

    default:
        return {};
    }
}

Qt::ItemFlags SuDebugModel::flags(const QModelIndex& index) const
{
    if (!index.isValid())
    {
        return Qt::NoItemFlags;
    }
    const auto* item = static_cast<const SuDebugThreadsItem*>(itemForIndex(index));
    if (!item || item->kind == Kind::Placeholder)
    {
        return Qt::NoItemFlags;
    }
    return Qt::ItemIsEnabled | Qt::ItemIsSelectable;
}

QModelIndex SuDebugModel::indexForThread(int threadId) const
{
    for (int row = 0; row < rootItem()->childCount(); ++row)
    {
        auto* item = static_cast<SuDebugThreadsItem*>(rootItem()->childAt(row));
        if (item->kind == Kind::Thread && item->threadId == threadId)
        {
            return indexFromItem(item);
        }
    }
    return {};
}

QModelIndex SuDebugModel::indexForFrame(int frameId) const
{
    for (int row = 0; row < rootItem()->childCount(); ++row)
    {
        auto* thread = static_cast<SuDebugThreadsItem*>(rootItem()->childAt(row));
        for (int childRow = 0; childRow < thread->childCount(); ++childRow)
        {
            auto* frame = static_cast<SuDebugThreadsItem*>(thread->childAt(childRow));
            if (frame->kind == Kind::Frame && frame->frameId == frameId)
            {
                return indexFromItem(frame);
            }
        }
    }
    return {};
}

QT_END_NAMESPACE
