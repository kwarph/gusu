// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuVariablesViewCreator.h"

#include "PluginInfo.h"
#include "SuVariablesModel.h"
#include "SuVariablesView.h"
#include "SuDebugViewTypes.h"
#include "SuIconNames.h"
#include "SuIcons.h"

#include <QcwTreeProxyModel.h>

#include <QIcon>

QT_BEGIN_NAMESPACE

QString SuVariablesViewCreator::defaultWindowTitle() const
{
    return tr("Variables");
}

QIcon SuVariablesViewCreator::defaultViewIcon() const
{
    return SuIcons::icon(SuIconNames::ViewVariables);
}

bool SuVariablesViewCreator::singleInstancePerWindow() const
{
    return true;
}

QcwView* SuVariablesViewCreator::doCreate(QWidget* parent, const QList<QVariant>& args)
{
    Q_UNUSED(args)

    auto* view = new SuVariablesView { parent };
    if (!view->setupUi(new SuVariablesModel { view }, new QcwTreeProxyModel { view }, false, true, false))
    {
        delete view;
        return nullptr;
    }
    return view;
}

QCW_PLUGIN_IMPLEMENT(SuVariablesViewCreator, SuDebugViewTypes::Variables)

QT_END_NAMESPACE
