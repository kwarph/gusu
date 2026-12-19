// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuRustPerspectiveCreator.h"
#include "SuRustPerspective.h"
#include "PluginInfo.h"
#include "SuIconNames.h"
#include "SuIcons.h"

#include <QcwWindow.h>

QT_BEGIN_NAMESPACE

QCW_PLUGIN_IMPLEMENT(SuRustPerspectiveCreator, "gusu.SuRustPerspective")

QIcon SuRustPerspectiveCreator::defaultPerspectiveIcon() const
{
    return SuIcons::icon(SuIconNames::Perspective);
}

QString SuRustPerspectiveCreator::defaultName() const
{
    return QString { "Rust" };
}

// QStringList SuRustPerspectiveCreator::defaultActionSetIds() const
//{
// }

QcwPerspective* SuRustPerspectiveCreator::doCreate(QcwWindow* window)
{
    return new SuRustPerspective { window };
}

QT_END_NAMESPACE
