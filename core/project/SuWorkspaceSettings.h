// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"

#include <QString>

QT_BEGIN_NAMESPACE

/**
 * @struct SuWorkspaceSettings
 * @brief The few settings that must be readable before a workspace is chosen.
 *
 * @details These values cannot live in QcwSettings: QcwSettings is per workspace, and the
 * application needs the last workspace and the "ask at startup" flag before it knows which
 * workspace to open. They therefore use the platform QSettings store.
 */
struct GUSU_EXPORT SuWorkspaceSettings
{
    static constexpr QLatin1String WorkspaceGroup { "gusu/workspace" };
    static constexpr QLatin1String LastWorkspace { "last" };
    static constexpr QLatin1String RecentWorkspaces { "recent" };

    /// The startup-dialog flag; a full key because the Global page owns its settings domain.
    static constexpr QLatin1String AskAtStartupKey { "gusu/global/askAtStartup" };

    /// The workspace opened last time; empty when none has been chosen on this machine.
    static QString lastWorkspace();

    /// Stores the last workspace; an empty value removes the key.
    static void setLastWorkspace(const QString& workspace);

    /// Whether the workspace dialog is shown even when a last workspace is known.
    static bool askAtStartup();

    /// Stores the startup-dialog preference.
    static void setAskAtStartup(bool ask);
};

QT_END_NAMESPACE
