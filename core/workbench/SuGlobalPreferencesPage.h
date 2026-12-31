// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"
#include "SuPreferencesPage.h"

QT_BEGIN_NAMESPACE

class QCheckBox;
class QComboBox;
class QLabel;
class QSpinBox;

/**
 * @class SuGlobalPreferencesPage
 * @brief Cross-project startup, save and build-through settings.
 *
 * @details The page groups the settings that are not owned by one project type: whether the
 * workspace dialog is shown at startup, whether dirty editors are saved before a build, whether
 * Run/Debug builds first, and the (reserved) autosave controls.
 *
 * `gusu/global/askAtStartup` must stay in the platform QSettings store: it is read before a
 * workspace is chosen, so it cannot use the workspace-scoped QcwSettings store. Every other
 * key goes through settings(), the page's provider like any other preferences page.
 *
 * Autosave is a stored preference only; no timer consumes it yet.
 */
class GUSU_EXPORT SuGlobalPreferencesPage : public SuPreferencesPage
{
    Q_OBJECT
public:
    explicit SuGlobalPreferencesPage(QWidget* parent = nullptr);

    QString settingsGroup() const override;
    QString name() const override;
    bool matchesFilter(const QString& filterText) const override;
    void restoreDefaults() override;
    void loadSettings() override;

protected:
    void retranslateUi() override;

private:
    void writeSettings();
    void populateToolEncodingCombo();

    QCheckBox* mAskAtStartup { nullptr };
    QCheckBox* mSaveBeforeBuild { nullptr };
    QCheckBox* mBuildBeforeRun { nullptr };
    QCheckBox* mAutosaveEnabled { nullptr };
    QSpinBox* mAutosaveInterval { nullptr };
    QLabel* mAutosaveIntervalLabel { nullptr };
    QLabel* mToolEncodingLabel { nullptr };
    QComboBox* mToolEncoding { nullptr };
    QLabel* mNote { nullptr };
};

QT_END_NAMESPACE
