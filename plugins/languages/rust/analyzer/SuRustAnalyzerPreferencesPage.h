// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <QcwPreferencesPage.h>

QT_BEGIN_NAMESPACE

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;

/**
 * @class SuRustAnalyzerPreferencesPage
 * @brief The rust-analyzer language-service settings.
 *
 * @details Edits the keys SuRustAnalyzerSettings reads when the service starts: executable,
 * extra arguments, and the optional cargo check on save. Changes apply to new sessions; an
 * already-running server keeps its arguments until it is restarted.
 */
class SuRustAnalyzerPreferencesPage : public QcwPreferencesPage
{
    Q_OBJECT
public:
    explicit SuRustAnalyzerPreferencesPage(QWidget* parent = nullptr);

    QString settingsGroup() const override;
    QString name() const override;
    bool matchesFilter(const QString& filterText) const override;
    void restoreDefaults() override;
    void loadSettings() override;

private:
    void writeSettings();

    QLineEdit* mExecutable { nullptr };
    QLabel* mExecutableStatus { nullptr };
    QLineEdit* mExtraArguments { nullptr };
    QCheckBox* mCheckOnSave { nullptr };
    QComboBox* mCheckCommand { nullptr };
};

QT_END_NAMESPACE
