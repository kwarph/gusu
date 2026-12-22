// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuPreferencesPage.h"

QT_BEGIN_NAMESPACE

class QCheckBox;
class QLabel;
class QPlainTextEdit;

/**
 * @class SuCppFileHeaderPreferencesPage
 * @brief The optional license/file header inserted into newly created C/C++ files.
 *
 * @details The page edits `gusu/cpp/fileHeader/enabled` and `gusu/cpp/fileHeader/template`.
 * An empty template means the built-in copyright line; the placeholders are expanded by
 * SuFileHeader when File > New creates a file.
 */
class SuCppFileHeaderPreferencesPage : public SuPreferencesPage
{
    Q_OBJECT
public:
    explicit SuCppFileHeaderPreferencesPage(QWidget* parent = nullptr);

    QString settingsGroup() const override;
    QString name() const override;
    bool matchesFilter(const QString& filterText) const override;
    void restoreDefaults() override;
    void loadSettings() override;

protected:
    void retranslateUi() override;

private:
    void writeSettings();

    QCheckBox* mEnabled { nullptr };
    QPlainTextEdit* mTemplate { nullptr };
    QLabel* mTemplateLabel { nullptr };
    QLabel* mPlaceholders { nullptr };
    QLabel* mNote { nullptr };
};

QT_END_NAMESPACE
