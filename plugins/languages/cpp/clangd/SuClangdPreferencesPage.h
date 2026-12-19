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
 * @class SuClangdPreferencesPage
 * @brief The clangd language-service settings.
 *
 * @details The page edits the keys SuClangdSettings reads when a clangd session starts:
 * executable, extra arguments, the formatting fallback style and background indexing. A change
 * takes effect for new sessions; an already-running server keeps its arguments until it is
 * restarted.
 */
class SuClangdPreferencesPage : public QcwPreferencesPage
{
    Q_OBJECT
public:
    explicit SuClangdPreferencesPage(QWidget* parent = nullptr);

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
    QComboBox* mFallbackStyle { nullptr };
    QCheckBox* mBackgroundIndex { nullptr };
};

QT_END_NAMESPACE
