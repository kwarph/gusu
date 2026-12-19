// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuRustDebugPerspectiveCreator.h"
#include "SuRustDebugPerspective.h"
#include "PluginInfo.h"

#include "SuIconNames.h"
#include "SuIcons.h"

#include <QcwWindow.h>

QT_BEGIN_NAMESPACE

QCW_PLUGIN_IMPLEMENT(SuRustDebugPerspectiveCreator, "gusu.SuRustDebugPerspective")

QIcon SuRustDebugPerspectiveCreator::defaultPerspectiveIcon() const
{
    return SuIcons::icon(SuIconNames::ViewDebug);
}

QString SuRustDebugPerspectiveCreator::defaultName() const
{
    return QString { "Rust Debug" };
}

// QStringList SuRustDebugPerspectiveCreator::defaultActionSetIds() const
//{
// }

QcwPerspective* SuRustDebugPerspectiveCreator::doCreate(QcwWindow* window)
{
    return new SuRustDebugPerspective { window };
}

QT_END_NAMESPACE
