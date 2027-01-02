// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuVersion.h"

#define QCW_PLUGIN_VERSION GUSU_VERSION_STR
#define QCW_PLUGIN_PROVIDER "Cheng Lei <kwarph@users.noreply.github.com>"
#define QCW_PLUGIN_UPDATE_TIME "2026-12-05 17:00:00 CST"
#define QCW_PLUGIN_DESCRIPTION "C/C++ toolchain provider"
#define QCW_PLUGIN_DETAILS "Declares cc/c++ tools and toolchain-file/sysroot/target options."

#include <QCoreApplication>
#include <QString>

namespace SuCppToolchainPlugin
{
inline QString displayName()
{
    return QCoreApplication::translate("SuCppToolchainProvider", "C/C++ Toolchain");
}
} // namespace SuCppToolchainPlugin
