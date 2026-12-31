// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuPreferencesPage.h"

QT_BEGIN_NAMESPACE

class QCheckBox;
class QComboBox;
class QGroupBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QSpinBox;

/**
 * @class SuEditorPreferencesPage
 * @brief The generic editor presentation and input preferences.
 *
 * @details The values are workspace-level SuEditorSettings; changing a control writes them
 * immediately and publishes the settings topic so every open editor applies them. Formatting
 * style remains clang-format's project `.clang-format`.
 */
class SuEditorPreferencesPage : public SuPreferencesPage
{
    Q_OBJECT
public:
    explicit SuEditorPreferencesPage(QWidget* parent = nullptr);

    QString settingsGroup() const override;
    QString name() const override;
    bool matchesFilter(const QString& filterText) const override;
    void restoreDefaults() override;
    void loadSettings() override;

protected:
    void retranslateUi() override;

private:
    void chooseFont();
    void useSystemFont();
    void updateFontDisplay();
    void populateEncodingCombo();
    void writeSettings();

    QGroupBox* mFontGroupBox { nullptr };
    QGroupBox* mInsertionGroupBox { nullptr };
    QGroupBox* mCompletionGroupBox { nullptr };
    QGroupBox* mVimGroupBox { nullptr };
    QGroupBox* mDisplayGroupBox { nullptr };
    QGroupBox* mEncodingGroupBox { nullptr };
    QLabel* mTabWidthLabel { nullptr };
    QLabel* mCompletionMinCharsLabel { nullptr };
    QLabel* mVimHint { nullptr };
    QLabel* mDefaultEncodingLabel { nullptr };
    QLabel* mNewFileLineEndingLabel { nullptr };
    QLabel* mEncodingNote { nullptr };
    QLineEdit* mFontEdit { nullptr };
    QPushButton* mFontButton { nullptr };
    QPushButton* mSystemFontButton { nullptr };
    QCheckBox* mOnlyMonospacedFonts { nullptr };
    QCheckBox* mEnableVim { nullptr };
    QSpinBox* mTabWidth { nullptr };
    QCheckBox* mInsertSpaces { nullptr };
    QCheckBox* mWordWrap { nullptr };
    QCheckBox* mShowWhitespace { nullptr };
    QCheckBox* mLineNumbers { nullptr };
    QCheckBox* mOverviewRuler { nullptr };
    QCheckBox* mAutoCompletion { nullptr };
    QSpinBox* mCompletionMinChars { nullptr };
    QCheckBox* mProblemsInline { nullptr };
    QCheckBox* mProblemsGutter { nullptr };
    QCheckBox* mProblemLines { nullptr };
    QCheckBox* mInformationProblems { nullptr };
    QCheckBox* mNewFileBom { nullptr };
    QComboBox* mDefaultEncoding { nullptr };
    QComboBox* mNewFileLineEnding { nullptr };
};

QT_END_NAMESPACE
