// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "QcwTreeModel.h"
#include "SuLanguageTypes.h"

#include <QList>
#include <QStringList>

QT_BEGIN_NAMESPACE

/**
 * @class SuTypeHierarchyModel
 * @brief The tree of one complete type hierarchy: ancestors above the current type and its
 *        descendants below it.
 *
 * @details The view fills the rows after it has collected the hierarchy from the language
 * service, so the model is a plain tree: a row with children is expandable, a leaf is not. The
 * top row is the most distant base type (or the current type when it has no base types); the
 * current type's descendants follow it.
 */
class SuTypeHierarchyModel : public QcwTreeModel
{
    Q_OBJECT

public:
    explicit SuTypeHierarchyModel(QObject* parent = nullptr);

    /// Removes every row.
    void clearTree();

    /// Appends @p item below @p parent (or as a top-level row). Returns the new row's index.
    QModelIndex addItem(const SuTypeHierarchyItem& item, const QModelIndex& parent = QModelIndex());

    /// The type item behind @p index; false for an invalid index or the invisible root.
    bool itemForIndex(const QModelIndex& index, SuTypeHierarchyItem* item) const;

    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;

protected:
    QcwTreeItem* createItem() const override;
    const QStringList& columnLabels() const override;
    void clearExtraData() override;

private:
    class Node;

    Node* nodeForIndex(const QModelIndex& index) const;

    QStringList mColumnLabels;
};

QT_END_NAMESPACE
