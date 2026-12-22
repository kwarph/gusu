// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"

#include "SuPreferencesPage.h"

QT_BEGIN_NAMESPACE

class QCheckBox;
class QComboBox;
class QLabel;

/**
 * @class SuDebuggerProjectPreferencesPage
 * @brief Project Properties page that selects the debugger for one project.
 *
 * @details The debugger list itself is machine-wide (`SuDebuggerStore`), so this page only
 * stores a sparse project override: `debug/debugger` = a SuDebuggerEntry id. An empty value
 * inherits the workspace default. The page is registered per project type (scope `cpp`/`rust`);
 * the project's QcwSettings provider supplies the INI.
 */
class GUSU_EXPORT SuDebuggerProjectPreferencesPage : public SuPreferencesPage
{
    Q_OBJECT
public:
    explicit SuDebuggerProjectPreferencesPage(QString scope, QString group, QWidget* parent = nullptr);

    QString settingsGroup() const override;
    QString name() const override;
    bool matchesFilter(const QString& filterText) const override;
    void restoreDefaults() override;
    void loadSettings() override;

protected:
    void retranslateUi() override;

private:
    void rebuildCombo(const QString& selectedId);
    void updateControls();
    void writeSettings();
    QString workspaceDefaultLabel() const;

    QString mScope;
    QString mGroup;
    QCheckBox* mOverride { nullptr };
    QComboBox* mDebugger { nullptr };
    QLabel* mDebuggerLabel { nullptr };
    QLabel* mInfo { nullptr };
    QLabel* mNote { nullptr };
};

QT_END_NAMESPACE
