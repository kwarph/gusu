// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuRegistersViewCreator.h"

#include "PluginInfo.h"
#include "SuRegistersModel.h"
#include "SuRegistersView.h"
#include "SuDebugViewTypes.h"
#include "SuIconNames.h"
#include "SuIcons.h"

#include "QcwTableProxyModel.h"

#include <QIcon>

QT_BEGIN_NAMESPACE

QString SuRegistersViewCreator::defaultWindowTitle() const
{
    return tr("Registers");
}

QIcon SuRegistersViewCreator::defaultViewIcon() const
{
    return SuIcons::icon(SuIconNames::ViewRegisters);
}

bool SuRegistersViewCreator::singleInstancePerWindow() const
{
    return true;
}

QcwView* SuRegistersViewCreator::doCreate(QWidget* parent, const QList<QVariant>& args)
{
    Q_UNUSED(args)

    auto* view = new SuRegistersView { parent };
    auto* model = new SuRegistersModel { view };
    auto* proxy = new QcwTableProxyModel { [model](int column)
    {
        return model->dataType(column);
    }, view };

    if (!view->setupUi(model, proxy, true, false))
    {
        delete view;
        return nullptr;
    }
    
    return view;
}

QCW_PLUGIN_IMPLEMENT(SuRegistersViewCreator, SuDebugViewTypes::Registers)

QT_END_NAMESPACE
