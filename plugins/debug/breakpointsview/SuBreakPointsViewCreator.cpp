// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuBreakPointsViewCreator.h"

#include "PluginInfo.h"
#include "SuBreakPointsView.h"
#include "SuBreakpointsModel.h"
#include "SuDebugViewTypes.h"
#include "SuIconNames.h"
#include "SuIcons.h"
#include "QcwTableProxyModel.h"

#include <QIcon>

QT_BEGIN_NAMESPACE

QString SuBreakPointsViewCreator::defaultWindowTitle() const
{
    return tr("Break Points");
}

QIcon SuBreakPointsViewCreator::defaultViewIcon() const
{
    return SuIcons::icon(SuIconNames::ViewBreakpoints);
}

bool SuBreakPointsViewCreator::singleInstancePerWindow() const
{
    return true;
}

QcwView* SuBreakPointsViewCreator::doCreate(QWidget* parent, const QList<QVariant>& args)
{
    Q_UNUSED(args)

    auto* view = new SuBreakPointsView { parent };
    auto* model = new SuBreakpointsModel { view };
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

QCW_PLUGIN_IMPLEMENT(SuBreakPointsViewCreator, SuDebugViewTypes::Breakpoints)

QT_END_NAMESPACE
