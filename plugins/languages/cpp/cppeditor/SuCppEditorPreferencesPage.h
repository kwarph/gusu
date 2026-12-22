// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuPreferencesPage.h"

QT_BEGIN_NAMESPACE

class QCheckBox;
class QLabel;

/**
 * @class SuCppEditorPreferencesPage
 * @brief C/C++-specific editor settings.
 *
 * @details The generic Editor page holds the settings every editor shares. This page is the
 * C/C++ editor's own group (`editor/cpp`); today it only has the clang-format-on-save switch,
 * which would be noise on editors whose language server cannot format.
 */
class SuCppEditorPreferencesPage : public SuPreferencesPage
{
    Q_OBJECT
public:
    explicit SuCppEditorPreferencesPage(QWidget* parent = nullptr);

    QString settingsGroup() const override;
    QString name() const override;
    bool matchesFilter(const QString& filterText) const override;
    void restoreDefaults() override;
    void loadSettings() override;

protected:
    void retranslateUi() override;

private:
    QCheckBox* mFormatOnSave { nullptr };
    QLabel* mNote { nullptr };
};

QT_END_NAMESPACE
