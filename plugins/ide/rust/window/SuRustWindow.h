// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuIdeWindow.h"

QT_BEGIN_NAMESPACE

/**
 * @class SuRustWindow
 * @brief The Rust IDE profile window: SuIdeWindow with the Rust perspectives.
 *
 * @details Rust uses the shared Build/Run/Debug menus and main toolbar; only the perspective
 * ids and the `rust/build/systems/` Build Settings group differ. Rust-specific commands can be
 * added here without touching the C++ product.
 */
class SuRustWindow : public SuIdeWindow
{
    Q_OBJECT

public:
    explicit SuRustWindow(QWidget* parent = nullptr);

protected:
    QString welcomeSummary() const override;
    QLatin1String defaultPerspectiveType() const override;
    QLatin1String debugPerspectiveType() const override;
    QString buildSettingsPagePrefix() const override;
};

QT_END_NAMESPACE
