// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuIdeWindow.h"

QT_BEGIN_NAMESPACE

/**
 * @class SuPythonWindow
 * @brief The Python IDE profile window: SuIdeWindow with the Python perspectives.
 *
 * @details Python uses the shared Build/Run/Debug menus and main toolbar; only the perspective
 * ids and the `python/build/systems/` Build Settings group differ. Python-specific commands can be
 * added here without touching the C++ product.
 */
class SuPythonWindow : public SuIdeWindow
{
    Q_OBJECT

public:
    explicit SuPythonWindow(QWidget* parent = nullptr);

protected:
    QLatin1String defaultPerspectiveType() const override;
    QLatin1String debugPerspectiveType() const override;
    QString buildSettingsPagePrefix() const override;
};

QT_END_NAMESPACE
