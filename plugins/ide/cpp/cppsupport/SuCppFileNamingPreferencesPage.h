// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuPreferencesPage.h"

QT_BEGIN_NAMESPACE

class QComboBox;
class QLabel;

/**
 * @class SuCppFileNamingPreferencesPage
 * @brief Suffixes and stem style for files created by File > New (C/C++).
 *
 * @details The page edits `gusu/cpp/fileNaming/*`; SuCppNewFile and its dialog preview use the
 * same SuCppFileNaming helper, so a change is visible in the next preview.
 */
class SuCppFileNamingPreferencesPage : public SuPreferencesPage
{
    Q_OBJECT
public:
    explicit SuCppFileNamingPreferencesPage(QWidget* parent = nullptr);

    QString settingsGroup() const override;
    QString name() const override;
    bool matchesFilter(const QString& filterText) const override;
    void restoreDefaults() override;
    void loadSettings() override;

protected:
    void retranslateUi() override;

private:
    void writeSettings();
    void updatePreview();

    QComboBox* mHeaderSuffix { nullptr };
    QComboBox* mSourceSuffix { nullptr };
    QComboBox* mStyle { nullptr };
    QLabel* mHeaderSuffixLabel { nullptr };
    QLabel* mSourceSuffixLabel { nullptr };
    QLabel* mStyleLabel { nullptr };
    QLabel* mPreview { nullptr };
    QLabel* mPreviewLabel { nullptr };
    QLabel* mNote { nullptr };
};

QT_END_NAMESPACE
