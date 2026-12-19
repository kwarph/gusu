// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuCppPerspectiveCreator.h"
#include "SuCppPerspective.h"
#include "PluginInfo.h"
#include "SuIconNames.h"
#include "SuIcons.h"

#include <QcwWindow.h>

QT_BEGIN_NAMESPACE

QCW_PLUGIN_IMPLEMENT(SuCppPerspectiveCreator, "gusu.SuCppPerspective")

QIcon SuCppPerspectiveCreator::defaultPerspectiveIcon() const
{
    return SuIcons::icon(SuIconNames::Perspective);
}

QString SuCppPerspectiveCreator::defaultName() const
{
    return QString { "C/C++" };
}

// QStringList SuCppPerspectiveCreator::defaultActionSetIds() const
//{
// }

QcwPerspective* SuCppPerspectiveCreator::doCreate(QcwWindow* window)
{
    return new SuCppPerspective { window };
}

QT_END_NAMESPACE
