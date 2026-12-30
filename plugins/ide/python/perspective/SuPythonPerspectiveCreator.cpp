// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuPythonPerspectiveCreator.h"
#include "SuPythonPerspective.h"
#include "PluginInfo.h"
#include "SuIconNames.h"
#include "SuIcons.h"

#include <QcwWindow.h>

QT_BEGIN_NAMESPACE

QCW_PLUGIN_IMPLEMENT(SuPythonPerspectiveCreator, "gusu.SuPythonPerspective")

QIcon SuPythonPerspectiveCreator::defaultPerspectiveIcon() const
{
    return SuIcons::icon(SuIconNames::Perspective);
}

QString SuPythonPerspectiveCreator::defaultName() const
{
    return QString { "Python" };
}

// QStringList SuPythonPerspectiveCreator::defaultActionSetIds() const
//{
// }

QcwPerspective* SuPythonPerspectiveCreator::doCreate(QcwWindow* window)
{
    return new SuPythonPerspective { window };
}

QT_END_NAMESPACE
