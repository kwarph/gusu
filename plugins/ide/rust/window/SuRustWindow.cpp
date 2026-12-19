// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuRustWindow.h"

#include "SuRustPerspectiveTypes.h"

QT_BEGIN_NAMESPACE

SuRustWindow::SuRustWindow(QWidget* parent) :
    SuIdeWindow { parent }
{
}

QLatin1String SuRustWindow::defaultPerspectiveType() const
{
    return SuRustPerspectiveTypes::Rust;
}

QLatin1String SuRustWindow::debugPerspectiveType() const
{
    return SuRustPerspectiveTypes::RustDebug;
}

QString SuRustWindow::buildSettingsPagePrefix() const
{
    return QStringLiteral("rust/build/systems/");
}

QT_END_NAMESPACE
