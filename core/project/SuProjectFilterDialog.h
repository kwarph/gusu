// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"

#include <QDialog>
#include <QHash>
#include <QString>
#include <QStringList>

QT_BEGIN_NAMESPACE

class QCheckBox;
class QLineEdit;
class QListWidget;
class QPushButton;

/**
 * @class SuProjectFilterDialog
 * @brief The dialog behind the Project view's "Project Filters..." action.
 *
 * @details The dialog edits the hard filters of SuProjectFilterState: one check box per built-in
 * item plus a list of custom name globs. It owns only the widget state while it is open; nothing
 * is applied until the user presses OK, so adding or removing patterns does not refilter the
 * tree on every keystroke. The caller reads enabledItems()/customPatterns() after Accepted and
 * hands them to SuProjectFilterState::apply().
 *
 * Patterns are name globs: @c * matches any sequence, @c ? one character, matching is
 * case-insensitive and covers the complete name. A trailing @c / on a custom pattern limits it
 * to folders. Restore Defaults resets both the check boxes and the custom list.
 *
 * @see SuProjectFilterState
 */
class GUSU_EXPORT SuProjectFilterDialog : public QDialog
{
    Q_OBJECT

public:
    /// Shows @p enabled by item id and @p customPatterns in the dialog's own widgets.
    SuProjectFilterDialog(const QHash<QString, bool>& enabled,
                          const QStringList& customPatterns,
                          QWidget* parent = nullptr);

    /// The check box states, keyed by item id.
    QHash<QString, bool> enabledItems() const;

    /// The custom pattern list, trimmed, in display order.
    QStringList customPatterns() const;

private:
    void addPattern();
    void removeSelectedPatterns();
    void restoreDefaults();
    void appendPattern(const QString& pattern);
    void updateRemoveState();

    QHash<QString, QCheckBox*> mChecks;
    QListWidget* mPatternList { nullptr };
    QLineEdit* mPatternEdit { nullptr };
    QPushButton* mRemoveButton { nullptr };
};

QT_END_NAMESPACE
