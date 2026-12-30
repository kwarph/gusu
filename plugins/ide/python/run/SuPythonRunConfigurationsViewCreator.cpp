// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuPythonRunConfigurationsViewCreator.h"

#include "PluginInfo.h"
#include "SuIconNames.h"
#include "SuIcons.h"
#include "SuPythonRunConfigurationsView.h"
#include "SuPythonViewTypes.h"

QT_BEGIN_NAMESPACE

QString SuPythonRunConfigurationsViewCreator::defaultWindowTitle() const
{
    return tr("Run Configurations");
}

QIcon SuPythonRunConfigurationsViewCreator::defaultViewIcon() const
{
    return SuIcons::icon(SuIconNames::ViewRunConsole);
}

QcwView* SuPythonRunConfigurationsViewCreator::doCreate(QWidget* parent, const QList<QVariant>& args)
{
    Q_UNUSED(args);
    return new SuPythonRunConfigurationsView { parent };
}

QCW_PLUGIN_IMPLEMENT(SuPythonRunConfigurationsViewCreator, SuPythonViewTypes::RunConfigurations)

QT_END_NAMESPACE
