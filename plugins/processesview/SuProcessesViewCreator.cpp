// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuProcessesViewCreator.h"

#include "PluginInfo.h"
#include "SuIconNames.h"
#include "SuIcons.h"
#include "SuProcessViewTypes.h"
#include "SuProcessesModel.h"
#include "SuProcessesView.h"

#include <QcwTableProxyModel.h>

QT_BEGIN_NAMESPACE

QString SuProcessesViewCreator::defaultWindowTitle() const
{
    return tr("Processes");
}

QIcon SuProcessesViewCreator::defaultViewIcon() const
{
    return SuIcons::icon(SuIconNames::ViewProcesses);
}

bool SuProcessesViewCreator::singleInstancePerWindow() const
{
    return true;
}

QcwView* SuProcessesViewCreator::doCreate(QWidget* parent, const QList<QVariant>& args)
{
    Q_UNUSED(args)

    auto* view = new SuProcessesView { parent };
    auto* model = new SuProcessesModel { view };
    auto* proxy = new QcwTableProxyModel { [model](int column)
    {
        return model->dataType(column);
    }, view };

    if (!view->setupUi(model, proxy, false, false))
    {
        delete view;
        return nullptr;
    }
    return view;
}

QCW_PLUGIN_IMPLEMENT(SuProcessesViewCreator, SuProcessViewTypes::Processes)

QT_END_NAMESPACE
