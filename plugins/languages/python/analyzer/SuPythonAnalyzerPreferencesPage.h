// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuPreferencesPage.h"

#include <QString>

QT_BEGIN_NAMESPACE

class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;

/**
 * @class SuPythonAnalyzerPreferencesPage
 * @brief Python type-checker/language-server settings.
 *
 * @details Selects the primary type checker (basedpyright, pyright, pyrefly or ty), an optional
 * executable override and extra arguments. Without an override the tool is resolved in
 * PyCharm's order: the selected interpreter's environment, then PATH, then uvx.
 */
class SuPythonAnalyzerPreferencesPage : public SuPreferencesPage
{
    Q_OBJECT
public:
    explicit SuPythonAnalyzerPreferencesPage(QWidget* parent = nullptr);

    QString settingsGroup() const override;
    QString name() const override;
    bool matchesFilter(const QString& filterText) const override;
    void restoreDefaults() override;
    void loadSettings() override;

protected:
    void retranslateUi() override;

private:
    void writeSettings();
    void updateStatus();
    void typeCheckerChanged();

    QComboBox* mTypeChecker { nullptr };
    QLineEdit* mExecutable { nullptr };
    QLabel* mStatus { nullptr };
    QLabel* mNote { nullptr };
    QPushButton* mBrowseButton { nullptr };
    QLineEdit* mExtraArguments { nullptr };
    QString mCurrentToolId;
};

QT_END_NAMESPACE
