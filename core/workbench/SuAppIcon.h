// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"

#include <QIcon>
#include <QString>

QT_BEGIN_NAMESPACE

/**
 * @struct SuAppIcon
 * @brief The running product's one application icon.
 *
 * @details The product descriptor from SuProductInfo supplies the icon resource. Every top-level
 * window of the process inherits it through QApplication::windowIcon() unless it explicitly sets
 * another icon, so windows, dialogs and detached views do not carry product icons of their own.
 * The About dialog and the shared-folder welcome page also read the icon here instead of naming
 * the resource themselves.
 */
struct GUSU_EXPORT SuAppIcon
{
    /// The resource or file path of the running product's icon.
    static QString resourcePath();

    /// The icon returned by QApplication::windowIcon() and shown in product chrome.
    static QIcon icon();

    /// Sets @ref icon as the process-wide QApplication window icon. Call once before any window
    /// or dialog exists; a process without a QApplication is left untouched.
    static void applyToApplication();
};

QT_END_NAMESPACE
