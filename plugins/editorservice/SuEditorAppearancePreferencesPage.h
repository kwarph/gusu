// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <QList>

#include <QcwPreferencesPage.h>

QT_BEGIN_NAMESPACE

class QCheckBox;
class QComboBox;
class QPushButton;

/**
 * @class SuEditorAppearancePreferencesPage
 * @brief The semantic color roles used by the editor, Problems and search marks.
 *
 * @details Syntax colors remain in SuEditorTheme; this page edits the non-syntax roles used
 * by the editor, Problems and VCS surfaces. The page and the
 * `appearance/version-control` page share SuColorScheme's `gusu/colors/<id>` keys.
 */
class SuEditorAppearancePreferencesPage : public QcwPreferencesPage
{
    Q_OBJECT
public:
    explicit SuEditorAppearancePreferencesPage(QWidget* parent = nullptr);

    QString settingsGroup() const override;
    QString name() const override;
    bool matchesFilter(const QString& filterText) const override;
    void restoreDefaults() override;
    void loadSettings() override;

private:
    struct ColorRow
    {
        int role { 0 };
        QPushButton* button { nullptr };
    };

    void updateButton(const ColorRow& row);
    void chooseColor(const ColorRow& row);
    void publish();
    void loadThemeSettings();
    void updateThemeControls();

    QList<ColorRow> mRows;
    QCheckBox* mFollowUi { nullptr };
    QComboBox* mLightTheme { nullptr };
    QComboBox* mDarkTheme { nullptr };
    QComboBox* mCurrentTheme { nullptr };
};

QT_END_NAMESPACE
