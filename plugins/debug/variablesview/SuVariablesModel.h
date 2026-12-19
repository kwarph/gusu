// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuDebugSession.h"

#include <QcwTreeModel.h>

#include <QMetaObject>
#include <QStringList>

#include <vector>

QT_BEGIN_NAMESPACE

/**
 * @class SuVariablesModel
 * @brief Flat `name | value | type` tree over the local scopes of the stopped frame.
 *
 * @details Locals and arguments have no parent rows: their variables are top-level rows. DAP
 * scopes with the `globals` hint are deliberately excluded (the same session also hands them to
 * no other view), so a stopped frame shows its locals instead of every file static and global in
 * the program. The model is a QcwTreeModel so the view is a SuTreeView with a QcwTreeProxyModel.
 * Children of an expandable variable are fetched lazily through
 * SuDebugSession::requestVariables(); the model only reads the session's cache.
 *
 * Within one thread/frame a stop merges new variables into the existing rows by name and emits
 * `dataChanged` for the cells that changed, instead of clearing the model; that keeps the tree,
 * expansion, selection and scroll position stable while the debuggee runs a loop. A full rebuild
 * happens only when the session or the top frame/function changes.
 *
 * Registers are not shown here any more; the Registers view is a flat SuTableView fed by
 * SuRegistersModel.
 */
class SuVariablesModel : public QcwTreeModel
{
    Q_OBJECT
public:
    enum Role
    {
        NameRole = Qt::UserRole + 100,
        ValueRole,
        TypeRole,
        ReferenceRole
    };

    explicit SuVariablesModel(QObject* parent = nullptr);
    ~SuVariablesModel() override;

    void setSession(SuDebugSession* session);
    SuDebugSession* session() const;

    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    Qt::ItemFlags flags(const QModelIndex& index) const override;

    /// First row named @p name (searched depth first), for tests and navigation.
    QModelIndex indexForName(const QString& name) const;

signals:
    /// The root rebuild is about to drop every row. The view snapshots/keeps its expanded paths
    /// around this pair so a step in the same frame does not collapse the tree.
    void aboutToRebuild();
    /// The root rows (or the empty model) are in place again.
    void rebuilt();

protected:
    QcwTreeItem* createItem() const override;
    const QStringList& columnLabels() const override;
    void clearExtraData() override;

private:
    void rebuild();
    void handleScopesChanged();
    void mergeScopes();
    void mergeScope(int variablesReference);
    void pruneRoots();
    void rebuildChildren(int variablesReference);
    void appendVariables(QcwTreeItem* parent, const QList<SuDebugVariable>& variables, bool announce);
    void addVariable(QcwTreeItem* parent, const SuDebugVariable& variable);
    void mergeVariables(QcwTreeItem* parent, const QList<SuDebugVariable>& variables, bool removeMissing);
    void updateVariable(QcwTreeItem* item, const SuDebugVariable& variable);
    void removePlaceholder(QcwTreeItem* parent);
    void ensurePlaceholder(QcwTreeItem* parent);
    QString currentFrameKey() const;
    QList<QcwTreeItem*> itemsForReference(int variablesReference) const;
    void collectItems(QcwTreeItem* parent, int variablesReference, QList<QcwTreeItem*>* matches) const;

private:
    SuDebugSession* mSession { nullptr };
    QStringList mColumns;
    QList<int> mScopeReferences;
    QString mFrameKey;
    std::vector<QMetaObject::Connection> mConnections;
};

QT_END_NAMESPACE
