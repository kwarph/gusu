// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuPreferencesPage.h"

QT_BEGIN_NAMESPACE

class QGroupBox;
class QLabel;
class QPlainTextEdit;
class QPushButton;

/**
 * @class SuCppTemplatesPreferencesPage
 * @brief Edits the C/C++ file templates File > New expands.
 *
 * @details The page is the editing entry point for what File > New writes: the class header and
 * source, and the standalone header and source. The values are the same ones `SuCppTemplates`
 * reads at creation time, so a change here applies to the next File > New without a restart.
 * The namespace is not a template setting: the New C++ Class dialog asks for it per class.
 *
 * A template is plain text with `${placeholder}` references (the page lists them). An empty
 * text removes the override and falls back to the built-in template; the per-template "Restore
 * Default" button puts the built-in text back into the editor as well, so the user sees what was
 * restored.
 *
 * @see SuCppTemplates, SuTextTemplate, SuCppNewFile
 */
class SuCppTemplatesPreferencesPage : public SuPreferencesPage
{
    Q_OBJECT

public:
    explicit SuCppTemplatesPreferencesPage(QWidget* parent = nullptr);

    QString settingsGroup() const override;
    QString name() const override;
    bool matchesFilter(const QString& filterText) const override;
    void restoreDefaults() override;
    void loadSettings() override;

protected:
    void retranslateUi() override;

private:
    void writeTemplate(const QString& key, const QPlainTextEdit* editor);
    void restoreTemplate(const QString& key, QPlainTextEdit* editor);

    QPlainTextEdit* mClassHeader { nullptr };
    QPlainTextEdit* mClassSource { nullptr };
    QPlainTextEdit* mHeaderFile { nullptr };
    QPlainTextEdit* mSourceFile { nullptr };
    QPushButton* mRestoreClassHeader { nullptr };
    QPushButton* mRestoreClassSource { nullptr };
    QPushButton* mRestoreHeaderFile { nullptr };
    QPushButton* mRestoreSourceFile { nullptr };
    QLabel* mHint { nullptr };
    QGroupBox* mClassHeaderGroup { nullptr };
    QGroupBox* mClassSourceGroup { nullptr };
    QGroupBox* mHeaderFileGroup { nullptr };
    QGroupBox* mSourceFileGroup { nullptr };
};

QT_END_NAMESPACE
