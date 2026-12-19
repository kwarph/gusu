// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuDebugViewCreator.h"

#include "PluginInfo.h"
#include "SuDebugModel.h"
#include "SuDebugView.h"
#include "SuDebugViewTypes.h"
#include "SuIconNames.h"
#include "SuIcons.h"

#include <QcwTreeProxyModel.h>

#include <QIcon>

QT_BEGIN_NAMESPACE

QString SuDebugViewCreator::defaultWindowTitle() const
{
    return tr("Debug");
}

QIcon SuDebugViewCreator::defaultViewIcon() const
{
    return SuIcons::icon(SuIconNames::ViewDebug);
}

bool SuDebugViewCreator::singleInstancePerWindow() const
{
    return true;
}

QcwView* SuDebugViewCreator::doCreate(QWidget* parent, const QList<QVariant>& args)
{
    Q_UNUSED(args)

    auto* view = new SuDebugView { parent };
    if (!view->setupUi(new SuDebugModel { view }, new QcwTreeProxyModel { view }, false, true, false))
    {
        delete view;
        return nullptr;
    }
    return view;
}

QCW_PLUGIN_IMPLEMENT(SuDebugViewCreator, SuDebugViewTypes::DebugView)

QT_END_NAMESPACE
