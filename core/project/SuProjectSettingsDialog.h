// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"

#include <QDialog>
#include <QString>

QT_BEGIN_NAMESPACE

class SuProject;

/**
 * @class SuProjectSettingsDialog
 * @brief Shows the project pages below one group prefix in a standalone dialog.
 *
 * @details A window command ("Build Settings") needs the project's build pages without the
 * whole Project Properties dialog. The pages come from the same SuProjectPreferences factories
 * the project view uses, filtered by @c groupPrefix and shown as tabs; each page gets the
 * project's INI provider and is loaded before it appears, so it edits GusuProject.ini exactly
 * like the Properties dialog would. Future build-system pages appear here automatically.
 */
class GUSU_EXPORT SuProjectSettingsDialog : public QDialog
{
    Q_OBJECT
public:
    /**
     * @param title The dialog title.
     * @param project The project whose pages are shown.
     * @param groupPrefix Only pages whose settingsGroup() starts with this prefix are shown,
     *        for example "cpp/build/systems/".
     * @param parent The owner of the dialog and of the pages it creates.
     */
    SuProjectSettingsDialog(const QString& title,
                            SuProject* project,
                            const QString& groupPrefix,
                            QWidget* parent = nullptr);
};

QT_END_NAMESPACE
