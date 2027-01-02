// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"

#include <QString>

QT_BEGIN_NAMESPACE

/**
 * @struct SuProductInfo
 * @brief Identity of the IDE product this process runs as.
 *
 * @details The application shell owns the descriptor: main() builds it from the product's stable
 * ids and hands it to SuWorkbench before the workbench initializes. Core UI such as the About
 * dialog and the shared-folder quick-start page reads it through SuProduct::info(), so no layer
 * has to inspect environment variables or infer the product from the window display name.
 */
struct GUSU_EXPORT SuProductInfo
{
    /// Stable machine id: "cpp", "rust" or "python".
    QString id;

    /// User-visible language name: "C/C++", "Rust" or "Python".
    QString language;

    /// Resource or file path of the product's application icon. Empty uses the shared gusu icon.
    /// The application shell passes the icon its executable owns; SuAppIcon resolves it once for
    /// QApplication, the About dialog and the shared-folder welcome page.
    QString iconResource;
};

/// The process-wide product descriptor and its one-time registration point.
namespace SuProduct
{
/// The descriptor set by the application shell; its fields are empty before setInfo().
GUSU_EXPORT const SuProductInfo& info();

/// Sets the process-wide descriptor. Call once from the application shell, before any window or
/// dialog exists.
GUSU_EXPORT void setInfo(SuProductInfo info);
} // namespace SuProduct

QT_END_NAMESPACE
