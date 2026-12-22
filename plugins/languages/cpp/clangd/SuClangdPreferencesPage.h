// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuPreferencesPage.h"

#include <QString>

QT_BEGIN_NAMESPACE

class QCheckBox;
class QComboBox;
class QGroupBox;
class QLabel;
class QLineEdit;
class QPushButton;

/**
 * @class SuClangdPreferencesPage
 * @brief The clangd language-service settings.
 *
 * @details The page edits the keys SuClangdSettings reads when a clangd session starts:
 * executable, extra arguments, the formatting fallback style and background indexing. A change
 * takes effect for new sessions; an already-running server keeps its arguments until it is
 * restarted.
 */
class SuClangdPreferencesPage : public SuPreferencesPage
{
    Q_OBJECT
public:
    explicit SuClangdPreferencesPage(QWidget* parent = nullptr);

    QString settingsGroup() const override;
    QString name() const override;
    bool matchesFilter(const QString& filterText) const override;
    void restoreDefaults() override;
    void loadSettings() override;

protected:
    void retranslateUi() override;

private:
    enum class ExecutableStatus
    {
        Auto,
        NotFound,
        Detected
    };

    void writeSettings();
    void updateExecutableStatus();

    QGroupBox* mExecutableGroup { nullptr };
    QLineEdit* mExecutable { nullptr };
    QLabel* mExecutableStatus { nullptr };
    QPushButton* mBrowseButton { nullptr };
    QPushButton* mDetectButton { nullptr };
    QLineEdit* mExtraArguments { nullptr };
    QLabel* mExtraArgumentsLabel { nullptr };
    QComboBox* mFallbackStyle { nullptr };
    QLabel* mFallbackStyleLabel { nullptr };
    QCheckBox* mBackgroundIndex { nullptr };
    QLabel* mNote { nullptr };

    ExecutableStatus mExecutableStatusKind { ExecutableStatus::Auto };
    QString mStatusExecutableText;
    QString mDetectedVersion;
    QString mDetectedPath;
};

QT_END_NAMESPACE
