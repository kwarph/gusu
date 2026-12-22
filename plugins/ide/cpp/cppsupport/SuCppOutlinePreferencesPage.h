// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuOutlineFilterItem.h"

#include <QList>

#include "SuPreferencesPage.h"

QT_BEGIN_NAMESPACE

class QCheckBox;
class QLabel;

/**
 * @class SuCppOutlinePreferencesPage
 * @brief The C/C++ Outline kind filters as a preferences page.
 *
 * @details It edits the same keys as the Outline view's filter dialog
 * (`gusu/cpp/outline/*`) and publishes the same change topic, so both entry points stay in
 * sync. The page lives in gscppsupport because the filter item list is language-specific.
 */
class SuCppOutlinePreferencesPage : public SuPreferencesPage
{
    Q_OBJECT
public:
    explicit SuCppOutlinePreferencesPage(QWidget* parent = nullptr);

    QString settingsGroup() const override;
    QString name() const override;
    bool matchesFilter(const QString& filterText) const override;
    void restoreDefaults() override;
    void loadSettings() override;

protected:
    void retranslateUi() override;

private:
    void writeFilter(const SuOutlineFilterItem& item, bool enabled);
    void publish();

    QList<SuOutlineFilterItem> mItems;
    QList<QCheckBox*> mChecks;
    QLabel* mNote { nullptr };
};

QT_END_NAMESPACE
