// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuOutlineFilterItem.h"

#include <QDialog>
#include <QList>

QT_BEGIN_NAMESPACE

class QListWidget;

/**
 * @class SuOutlineFilterDialog
 * @brief The dialog the Outline's Filter action pops up: one check box per symbol kind.
 *
 * @details The dialog owns no state of its own: it shows the items with the enabled flags it was
 * given and emits filterToggled() for every check-box change, including the ones the Check All
 * and Uncheck All buttons produce. The caller applies the toggle to its Outline model, which
 * persists it and refilters, so the change is visible while the dialog is still open. There is
 * no Apply button for that reason.
 */
class SuOutlineFilterDialog : public QDialog
{
    Q_OBJECT

public:
    /// Shows @p items; @p enabled holds one flag per item, in the same order.
    SuOutlineFilterDialog(const QList<SuOutlineFilterItem>& items,
                          const QList<bool>& enabled,
                          QWidget* parent = nullptr);

signals:
    /// The user toggled the filter stored under @p settingKey.
    void filterToggled(const QString& settingKey, bool enabled);

private:
    void setAllChecked(bool checked);

    QListWidget* mList { nullptr };
};

QT_END_NAMESPACE
