// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuPythonWindow.h"

#include "SuPythonPerspectiveTypes.h"

QT_BEGIN_NAMESPACE

SuPythonWindow::SuPythonWindow(QWidget* parent) :
    SuIdeWindow { parent }
{
}

QLatin1String SuPythonWindow::defaultPerspectiveType() const
{
    return SuPythonPerspectiveTypes::Python;
}

QLatin1String SuPythonWindow::debugPerspectiveType() const
{
    return SuPythonPerspectiveTypes::PythonDebug;
}

QString SuPythonWindow::buildSettingsPagePrefix() const
{
    return QStringLiteral("python/build/systems/");
}

QT_END_NAMESPACE
