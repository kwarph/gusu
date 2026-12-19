// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"
#include "SuProjectFilters.h"

#include <QcwTreeProxyModel.h>

#include <QPointer>

QT_BEGIN_NAMESPACE

/**
 * @class SuProjectProxyModel
 * @brief Sorts a project tree with directories before files, then by name, and applies the
 *        Project view's hard filters.
 *
 * @details QSortFilterProxyModel's default string comparison interleaves files and
 * directories alphabetically. The project tree reads better with the classic explorer order:
 * every directory at a level first, then every file, each group ascending and case-insensitive.
 * Filtering and the rest of QcwTreeProxyModel's behaviour are inherited unchanged.
 *
 * isRowExcluded() answers from SuProjectFilterState, so a hard-filtered row is invisible to the
 * dynamic filter text as well: QcwTreeProxyModel consults the gate before the text comparison
 * and for every ancestor and descendant candidate, which keeps a hidden folder and its children
 * out of the tree without fetching them.
 *
 * Each Project view owns one state and hands it to this proxy, so windows filter independently;
 * a proxy built without one creates a private state, which is convenient for tests. The proxy
 * refilters itself whenever the state reports a change.
 */
class GUSU_EXPORT SuProjectProxyModel : public QcwTreeProxyModel
{
    Q_OBJECT

public:
    /// Builds a proxy with a private filter state that starts with every filter off.
    explicit SuProjectProxyModel(QObject* parent = nullptr);

    /// Builds a proxy over @p filters; a null state falls back to a private one.
    SuProjectProxyModel(SuProjectFilterState* filters, QObject* parent);

    /// The filter state this proxy consults; never null.
    SuProjectFilterState* filterState() const;

    /// Follows the hard filters and guards the source-model mutations of the proxy.
    void setSourceModel(QAbstractItemModel* sourceModel) override;

protected:
    bool lessThan(const QModelIndex& left, const QModelIndex& right) const override;
    bool isRowExcluded(const QModelIndex& sourceIndex) const override;
    bool filterAcceptsRow(int sourceRow, const QModelIndex& sourceParent) const override;

private:
    void followFilterState();
    void refilter();

    QPointer<SuProjectFilterState> mFilters;
    QList<QMetaObject::Connection> mSourceConnections;
    bool mSourceMutating { false };
    bool mBatchingSourceUpdate { false };
};

QT_END_NAMESPACE
