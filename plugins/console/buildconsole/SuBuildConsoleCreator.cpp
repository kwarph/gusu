// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuBuildConsoleCreator.h"

#include "PluginInfo.h"

#include "SuIconNames.h"
#include "SuIcons.h"
#include "SuConsoleTypes.h"
#include "SuBuildConsole.h"

QT_BEGIN_NAMESPACE

QCW_PLUGIN_IMPLEMENT(SuBuildConsoleCreator, SuConsoleTypes::BuildConsole)

QString SuBuildConsoleCreator::defaultWindowTitle() const
{
    return tr("Build");
}

QIcon SuBuildConsoleCreator::defaultViewIcon() const
{
    return SuIcons::icon(SuIconNames::ViewBuildConsole);
}

bool SuBuildConsoleCreator::singleInstancePerWindow() const
{
    return true;
}

QcwView* SuBuildConsoleCreator::doCreate(QWidget* parent, const QList<QVariant>& args)
{
    Q_UNUSED(args);

    auto console = new SuBuildConsole { parent };
    console->setupUi(true);

    return console;
}

QT_END_NAMESPACE
