// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"

QT_BEGIN_NAMESPACE

class QAbstractItemView;
class QObject;

/**
 * @class SuItemViewDefaults
 * @brief Applies the shared item-view appearance to views outside the SuTreeView/SuTableView family.
 *
 * @details A view built on SuTreeView or SuTableView gets its appearance from QcwTreeView and
 * QcwTableView: fixed 26 px rows (QcwFixedRowHeightItemDelegate::RowHeight), 16 px icons and
 * overlay scroll bars, plus a 16 px hierarchy indentation for trees. A dialog that owns a plain
 * QTreeWidget or QListWidget does not go through those widgets, so it repeats the same settings
 * here instead of inventing its own values. Keeping the call in one place is what makes every row
 * in the IDE the same height, including the ones in VCS and filter dialogs.
 *
 * @note Call it once, while the view is being configured and before it is shown. It installs a
 *       @c QcwFixedRowHeightItemDelegate, so pass a view whose delegate you do not otherwise
 *       customize; a view that paints its own rows keeps calling @c setItemDelegate() after this
 *       with a delegate derived from @c QcwFixedRowHeightItemDelegate.
 *
 * @see SuTreeView, SuTableView, QcwFixedRowHeightItemDelegate
 */
class GUSU_EXPORT SuItemViewDefaults
{
public:
    SuItemViewDefaults() = delete;

    /**
     * @brief Gives @p view the default row height, icon size, indentation and overlay scroll bars.
     * @param view The view to configure; a null value is ignored.
     * @param owner The object that owns the scroll-bar attachment, normally the dialog. A null
     *              value attaches it to @p view instead.
     */
    static void apply(QAbstractItemView* view, QObject* owner);
};

QT_END_NAMESPACE
