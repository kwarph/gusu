// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuPythonDebugPerspectiveCreator.h"
#include "SuPythonDebugPerspective.h"
#include "PluginInfo.h"

#include "SuIconNames.h"
#include "SuIcons.h"

#include <QcwWindow.h>

QT_BEGIN_NAMESPACE

QCW_PLUGIN_IMPLEMENT(SuPythonDebugPerspectiveCreator, "gusu.SuPythonDebugPerspective")

QIcon SuPythonDebugPerspectiveCreator::defaultPerspectiveIcon() const
{
    return SuIcons::icon(SuIconNames::ViewDebug);
}

QString SuPythonDebugPerspectiveCreator::defaultName() const
{
    return QString { "Python Debug" };
}

// QStringList SuPythonDebugPerspectiveCreator::defaultActionSetIds() const
//{
// }

QcwPerspective* SuPythonDebugPerspectiveCreator::doCreate(QcwWindow* window)
{
    return new SuPythonDebugPerspective { window };
}

QT_END_NAMESPACE
