// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuTypeHierarchyViewCreator.h"

#include "PluginInfo.h"
#include "SuIconNames.h"
#include "SuIcons.h"
#include "SuTypeHierarchyModel.h"
#include "SuTypeHierarchyTypes.h"
#include "SuTypeHierarchyView.h"

#include <QcwTreeProxyModel.h>

QT_BEGIN_NAMESPACE

QCW_PLUGIN_IMPLEMENT(SuTypeHierarchyViewCreator, SuTypeHierarchyTypes::View)

QString SuTypeHierarchyViewCreator::defaultWindowTitle() const
{
    return tr("Type Hierarchy");
}

QIcon SuTypeHierarchyViewCreator::defaultViewIcon() const
{
    return SuIcons::icon(SuIconNames::ViewTypeHierarchy);
}

bool SuTypeHierarchyViewCreator::singleInstancePerWindow() const
{
    return true;
}

QcwView* SuTypeHierarchyViewCreator::doCreate(QWidget* parent, const QList<QVariant>& args)
{
    Q_UNUSED(args)

    auto* view = new SuTypeHierarchyView { parent };
    auto* model = new SuTypeHierarchyModel { view };
    auto* proxy = new QcwTreeProxyModel { view };
    proxy->setSourceModel(model);
    if (!view->setupUi(model, proxy, false, true, false))
    {
        delete view;
        return nullptr;
    }
    return view;
}

QT_END_NAMESPACE
