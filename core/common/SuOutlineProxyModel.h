// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"
#include "SuOutlineEntry.h"
#include "SuOutlineFilterItem.h"

#include <QcwTreeProxyModel.h>

#include <QList>
#include <QSet>
#include <QString>

QT_BEGIN_NAMESPACE

/**
 * @class SuOutlineProxyModel
 * @brief The view-facing Outline model: kind filters and document-offset mapping over a
 *        language source model.
 *
 * @details Languages supply an SuOutlineModel (or a subclass of it) with the symbols; this
 * proxy answers what the Outline view needs:
 * - the rows the enabled filters allow, through isRowExcluded() over
 *   SuOutlineRoles::FilterKeyRole (a disabled kind hides the row and, because a tree cannot
 *   reach a child without its parent, its subtree);
 * - indexForPosition() maps the current editor cursor onto the deepest row covering it, so the
 *   view can select and scroll;
 * - positionForIndex() maps an activated row back to the document offset the editor reveals.
 *
 * The enabled state of a filter is not a member of the item: every model of a language reads
 * the same QcwSettings value, so the state stays consistent across editors and windows. A
 * change is announced on SuOutlineFilterKeys::ChangedTopic, which every instance follows.
 *
 * A language subclass stays in charge of its data: it overrides doRefresh() to request symbols
 * when the view attaches the model, and onActiveChanged() to stop asking while the model is
 * detached. The base class keeps the filter bookkeeping around those hooks.
 */
class GUSU_EXPORT SuOutlineProxyModel : public QcwTreeProxyModel
{
    Q_OBJECT

public:
    explicit SuOutlineProxyModel(QObject* parent = nullptr);

    /// The filters this language offers, in dialog order.
    QList<SuOutlineFilterItem> filterItems() const;

    /// Replaces the filter list; the enabled state of every item is re-read from the settings.
    void setFilterItems(const QList<SuOutlineFilterItem>& items);

    /// The stored state of @p settingKey; an unknown key is enabled.
    bool isFilterEnabled(const QString& settingKey) const;

    /// Stores @p enabled, refilters and announces the change to every other Outline model.
    void setFilterEnabled(const QString& settingKey, bool enabled);

    /// The deepest row whose covered range contains @p position, mapped into this proxy; the
    /// invalid index when nothing covers it (or when the row is filtered out). @p anchor is tried
    /// when @p position matches nothing, which keeps a selection working when one end of it lies
    /// outside every symbol.
    QModelIndex indexForPosition(int position, int anchor = -1) const;

    /// The document offset @p index reveals, or -1 when the row does not navigate.
    int positionForIndex(const QModelIndex& index) const;

    /// The offset where the symbol's own name ends, for the navigation highlight; -1 when the
    /// row does not navigate or the language model has no precise end.
    int highlightEndForIndex(const QModelIndex& index) const;

    /// Called by the Outline view when it attaches this model: asks the subclass for fresh data.
    /// Detached models ignore it.
    void refresh();

    /// Called by the Outline view when it shows or stops showing this model.
    void setActive(bool active);

protected:
    bool isRowExcluded(const QModelIndex& sourceIndex) const override;

    /// Language hook of refresh(): request symbols for the attached editor.
    virtual void doRefresh()
    {
    }

    /// Language hook of setActive(): stop or resume the request timer.
    virtual void onActiveChanged(bool active)
    {
        Q_UNUSED(active)
    }

private:
    void reloadFilterState();
    void refilter();
    QModelIndex deepestIndexAt(int position) const;

    QList<SuOutlineFilterItem> mFilterItems;
    QSet<QString> mHiddenKeys;
    bool mActive { false };
};

QT_END_NAMESPACE
