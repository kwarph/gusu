// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <QcwTreeModel.h>

#include <QMetaObject>
#include <QStringList>

#include <vector>

QT_BEGIN_NAMESPACE

class SuDebugSession;

/**
 * @class SuDebugModel
 * @brief Single-column Debug tree: threads are roots, their frames are children.
 *
 * @details The model is a QcwTreeModel so the Debug view can be a SuTreeView with a
 * QcwTreeProxyModel (filter, expand/collapse and column configuration come from there). It is a
 * projection of SuDebugSession, owned by the view creator like the other debug projections.
 *
 * A thread whose stack has not been fetched yet carries one placeholder row; the view requests
 * SuDebugSession::requestFrames() when the row is expanded and the frame children replace the
 * placeholder when framesChanged() arrives. The session keeps the per-thread cache, so expanding
 * another thread never replaces the selected one.
 */
class SuDebugModel : public QcwTreeModel
{
    Q_OBJECT
public:
    enum class Kind
    {
        Thread,
        Frame,
        Placeholder
    };

    enum Role
    {
        KindRole = Qt::UserRole + 100,
        ThreadIdRole,
        FrameIdRole,
        PathRole,
        LineRole,
        ColumnRole
    };

    explicit SuDebugModel(QObject* parent = nullptr);
    ~SuDebugModel() override;

    /// Attaches to @p session (or detaches with nullptr) and resets the tree.
    void setSession(SuDebugSession* session);
    SuDebugSession* session() const;

    /**
     * @brief Detaches from the session but keeps the last threads/frames as a finished snapshot.
     * @details The service deletes the SuDebugSession when a session ends; the rows carry copied
     * values, so the view can keep showing what the session last looked like. The model dims the
     * rows and the view names the program in its status label. The next setSession() rebuilds.
     */
    void finishSession();
    bool isFinished() const;

    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    Qt::ItemFlags flags(const QModelIndex& index) const override;

    /// The thread row, or an invalid index when the thread is not in the last thread list.
    QModelIndex indexForThread(int threadId) const;
    /// The frame row of a materialized frame, or an invalid index.
    QModelIndex indexForFrame(int frameId) const;

protected:
    QcwTreeItem* createItem() const override;
    const QStringList& columnLabels() const override;
    void clearExtraData() override;

private:
    void rebuild();
    void populateThread(QcwTreeItem* thread);

private:
    SuDebugSession* mSession { nullptr };
    bool mFinished { false };
    QStringList mColumns;
    std::vector<QMetaObject::Connection> mConnections;
};

QT_END_NAMESPACE
