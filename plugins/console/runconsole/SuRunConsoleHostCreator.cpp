// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuRunConsoleHostCreator.h"

#include "PluginInfo.h"
#include "SuRunConsoleHost.h"
#include "SuRunViewTypes.h"

#include "SuIconNames.h"
#include "SuIcons.h"


QT_BEGIN_NAMESPACE

QString SuRunConsoleHostCreator::defaultWindowTitle() const
{
    return tr("Run");
}

QIcon SuRunConsoleHostCreator::defaultViewIcon() const
{
    return SuIcons::icon(SuIconNames::ViewRunConsole);
}

QcwView* SuRunConsoleHostCreator::doCreate(QWidget* parent, const QList<QVariant>& args)
{
    Q_UNUSED(args);
    return new SuRunConsoleHost { parent };
}

QCW_PLUGIN_IMPLEMENT(SuRunConsoleHostCreator, SuRunViewTypes::RunConsoleHost)

QT_END_NAMESPACE
