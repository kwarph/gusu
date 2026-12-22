// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <QList>

#include "SuPreferencesPage.h"

QT_BEGIN_NAMESPACE

class QGroupBox;
class QLabel;
class QPushButton;

/**
 * @class SuVcsColorsPreferencesPage
 * @brief The VCS status accents shared by the project tree, editor tabs and Changes rows.
 *
 * @details The page is the VCS-side view of SuColorScheme; the editor appearance page owns
 * diagnostics/search/occurrence. Both persist `gusu/colors/<id>`.
 */
class SuVcsColorsPreferencesPage : public SuPreferencesPage
{
    Q_OBJECT
public:
    explicit SuVcsColorsPreferencesPage(QWidget* parent = nullptr);

    QString settingsGroup() const override;
    QString name() const override;
    bool matchesFilter(const QString& filterText) const override;
    void restoreDefaults() override;
    void loadSettings() override;

protected:
    void retranslateUi() override;

private:
    struct ColorRow
    {
        int role { 0 };
        QPushButton* button { nullptr };
        QLabel* label { nullptr };
    };

    void updateButton(const ColorRow& row);
    void chooseColor(const ColorRow& row);

    QList<ColorRow> mRows;
    QGroupBox* mColorsGroup { nullptr };
    QLabel* mColorsHint { nullptr };
};

QT_END_NAMESPACE
