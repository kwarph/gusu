// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"

#include <QString>
#include <QStringList>
#include <QVariant>

QT_BEGIN_NAMESPACE

/// The editor a build-system setting needs.
enum class SuBuildSettingKind
{
    Boolean,
    Integer,
    Text,
    Choice,
    StringList, ///< Space-separated; split with QProcess::splitCommand.
    File,       ///< Text path plus a Browse button.
    ToolchainChoice, ///< Combo fed by SuCompilerStore entries for toolchainProviderId.
    InterpreterChoice ///< Combo fed by SuInterpreterStore entries for toolchainProviderId.
};

/**
 * @struct SuBuildSettingField
 * @brief One build-system-specific field an adapter contributes to the project Build page.
 *
 * @details Core does not interpret @c key. A build-system page stores it as
 * `build/<systemId>/<key>` and a toolchain page as `toolchain/<providerId>/<key>` (project
 * file, or the same key with `gusu/` in workspace settings). The owning adapter/provider reads
 * the value from `SuBuildRequest::configuration.options` or `toolchainOptions`. Generic
 * settings (parallel jobs, build arguments, build directory) live in SuBuildConfiguration and
 * the shared Build page.
 */
struct GUSU_EXPORT SuBuildSettingField
{
    QString key;   ///< Project setting suffix, e.g. "generator".
    QString label; ///< Translated label for the form row.
    QString toolTip;
    SuBuildSettingKind kind { SuBuildSettingKind::Text };
    QVariant defaultValue;
    QStringList choices;     ///< Used by SuBuildSettingKind::Choice.
    bool editable { false }; ///< A Choice may accept a value outside @c choices.
    /// Used by SuBuildSettingKind::ToolchainChoice: "cpp", "rust", ...
    QString toolchainProviderId;
};

QT_END_NAMESPACE
