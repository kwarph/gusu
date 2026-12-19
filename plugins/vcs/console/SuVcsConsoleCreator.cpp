// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuVcsConsoleCreator.h"

#include "PluginInfo.h"

#include "SuIconNames.h"
#include "SuIcons.h"
#include "SuVcsConsole.h"
#include "SuVcsViewTypes.h"

QT_BEGIN_NAMESPACE

QCW_PLUGIN_IMPLEMENT(SuVcsConsoleCreator, SuVcsViewTypes::Console)

QString SuVcsConsoleCreator::defaultWindowTitle() const
{
    return tr("Git");
}

QIcon SuVcsConsoleCreator::defaultViewIcon() const
{
    return SuIcons::icon(SuIconNames::Terminal);
}

bool SuVcsConsoleCreator::singleInstancePerWindow() const
{
    return true;
}

QcwView* SuVcsConsoleCreator::doCreate(QWidget* parent, const QList<QVariant>& args)
{
    Q_UNUSED(args)

    auto* console = new SuVcsConsole { parent };
    console->setupUi(true);
    return console;
}

QT_END_NAMESPACE
