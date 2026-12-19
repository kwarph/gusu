// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuCppDebugPerspectiveCreator.h"
#include "SuCppDebugPerspective.h"
#include "PluginInfo.h"

#include "SuIconNames.h"
#include "SuIcons.h"

#include <QcwWindow.h>

QT_BEGIN_NAMESPACE

QCW_PLUGIN_IMPLEMENT(SuCppDebugPerspectiveCreator, "gusu.SuCppDebugPerspective")

QIcon SuCppDebugPerspectiveCreator::defaultPerspectiveIcon() const
{
    return SuIcons::icon(SuIconNames::ViewDebug);
}

QString SuCppDebugPerspectiveCreator::defaultName() const
{
    return QString { "C/C++ Debug" };
}

// QStringList SuCppDebugPerspectiveCreator::defaultActionSetIds() const
//{
// }

QcwPerspective* SuCppDebugPerspectiveCreator::doCreate(QcwWindow* window)
{
    return new SuCppDebugPerspective { window };
}

QT_END_NAMESPACE
