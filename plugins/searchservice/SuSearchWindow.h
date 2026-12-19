// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <QApplication>
#include <QWidget>

#include <QcwView.h>
#include <QcwWindow.h>

QT_BEGIN_NAMESPACE

/**
 * @brief The window a search origin belongs to.
 *
 * @details A view answers its owning window directly; any other widget uses its top-level
 * window; the active window is the last resort. The origin is never cached by a service.
 */
inline QcwWindow* searchWindowForOrigin(QWidget* origin)
{
    if (auto* view = qobject_cast<QcwView*>(origin))
    {
        if (auto* window = view->owningWindow())
        {
            return window;
        }
    }

    if (origin)
    {
        if (auto* window = qobject_cast<QcwWindow*>(origin->window()))
        {
            return window;
        }
    }

    return qobject_cast<QcwWindow*>(QApplication::activeWindow());
}

QT_END_NAMESPACE
