// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"

#include <QToolBar>

QT_BEGIN_NAMESPACE

/**
 * @class SuToolBar
 * @brief Tool bar used by gusu view chrome; every instance shares the same icon size.
 *
 * @details 16x16 matches the bundled codicons' design grid and the tool bars QCW builds for the
 * perspective and the placed tool bars, so the chrome looks the same in every view.
 * Defining the size here instead of per view keeps a new view from silently falling back to
 * the style's PM_ToolBarIconSize, which differs between Qt styles and themes — that fallback
 * is what made the Executables, Outline and Project tool bars render larger than the Build
 * console's.
 *
 * The subclass only fixes the size and default properties; callers still choose their own
 * toolButtonStyle, object name and extra actions.
 */
class GUSU_EXPORT SuToolBar : public QToolBar
{
public:
    /// Icon size of every gusu view tool bar, in logical pixels.
    static constexpr int IconSize = 16;

    explicit SuToolBar(QWidget* parent = nullptr);

    /// Title variant, mirroring the QToolBar constructor.
    SuToolBar(const QString& title, QWidget* parent = nullptr);
};

QT_END_NAMESPACE
