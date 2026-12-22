// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuDebuggerScanner.h"

#include "SuPreferencesPage.h"

QT_BEGIN_NAMESPACE

class SuDebuggerPreferencesPagePrivate;

/**
 * @class SuDebuggerPreferencesPage
 * @brief The Debugger page for one toolchain scope: detected debuggers, manual entries and
 *        the default selection.
 *
 * @details Mirrors QtCreator's Debuggers page without the device selector and cloning. The
 * list is machine-wide (`gusu/debug/<scope>/debuggers`); the default id
 * (`gusu/debug/<scope>/default`) is what the DAP client starts when `gusu/debug/adapter` is
 * not explicitly set. A debugger without a DAP adapter stays listed but cannot start a session.
 */
class GUSU_EXPORT SuDebuggerPreferencesPage : public SuPreferencesPage
{
    Q_OBJECT
public:
    explicit SuDebuggerPreferencesPage(QString scope,
                                       QList<SuDebuggerKind> kinds,
                                       QString group,
                                       QWidget* parent = nullptr);

    ~SuDebuggerPreferencesPage() override;

    QString settingsGroup() const override;
    QString name() const override;
    bool matchesFilter(const QString& filterText) const override;
    void restoreDefaults() override;
    void loadSettings() override;

protected:
    void retranslateUi() override;

private:
    SuDebuggerPreferencesPagePrivate* impl;
};

QT_END_NAMESPACE
