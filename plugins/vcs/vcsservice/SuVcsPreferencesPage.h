// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuPreferencesPage.h"

QT_BEGIN_NAMESPACE

class QComboBox;
class QLabel;
class QLineEdit;

/**
 * @class SuVcsPreferencesPage
 * @brief The small VCS preference page: Git executable and the default pull strategy.
 *
 * @details Values live in workspace-level QcwSettings under @c gusu/vcs/. The provider reads the
 * Git executable at start() (a change applies to the next run) and the pull strategy on every
 * pull request, so changing it does not need a restart. There is deliberately no credential UI:
 * authentication stays with the system credential helper/SSH agent.
 */
class SuVcsPreferencesPage : public SuPreferencesPage
{
    Q_OBJECT
public:
    explicit SuVcsPreferencesPage(QWidget* parent = nullptr);

    QString settingsGroup() const override;
    QString name() const override;
    bool matchesFilter(const QString& filterText) const override;
    void restoreDefaults() override;
    void loadSettings() override;

    QComboBox* pullModeCombo() const;
    QLineEdit* gitExecutableEdit() const;

protected:
    void retranslateUi() override;

private:
    void writeSettings();

    QComboBox* mPullMode { nullptr };
    QLabel* mPullLabel { nullptr };
    QLabel* mGitExecutableLabel { nullptr };
    QLineEdit* mGitExecutable { nullptr };
    QLabel* mScopeHint { nullptr };
    QLabel* mHint { nullptr };
};

QT_END_NAMESPACE
