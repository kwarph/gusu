// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"
#include "SuOutlineEntry.h"

#include <QcwTreeModel.h>

#include <QStringList>

QT_BEGIN_NAMESPACE

/**
 * @class SuOutlineModel
 * @brief The language-neutral source model of an Outline tree.
 *
 * @details A language editor's model either fills this class through addEntry() or subclasses
 * it; the rows carry an SuOutlineEntry and answer the SuOutlineRoles every Outline consumer
 * reads. The class knows nothing about LSP symbols, filters or the view: a language model
 * converts its document symbols into entries, and SuOutlineProxyModel adds filtering and cursor
 * mapping on top.
 *
 * addEntry() builds the item with its data before the row becomes visible, so the proxy model
 * filters a new row with its real kind instead of accepting it as an empty one.
 */
class GUSU_EXPORT SuOutlineModel : public QcwTreeModel
{
    Q_OBJECT

public:
    explicit SuOutlineModel(QObject* parent = nullptr);

    /// Removes every row.
    void clearRows();

    /// Appends @p entry as the last child of @p parent, or as a top-level row when @p parent is
    /// invalid. Returns the index of the new row, or an invalid index when @p parent does not
    /// name a row.
    QModelIndex addEntry(const SuOutlineEntry& entry, const QModelIndex& parent = QModelIndex());

    QVariant data(const QModelIndex& index, int role) const override;

protected:
    QcwTreeItem* createItem() const override;
    const QStringList& columnLabels() const override;
    void clearExtraData() override;

private:
    QStringList mColumnLabels;
};

QT_END_NAMESPACE
