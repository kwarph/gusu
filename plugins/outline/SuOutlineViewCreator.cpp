// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuOutlineViewCreator.h"

#include "PluginInfo.h"
#include "SuOutlineModel.h"
#include "SuOutlineProxyModel.h"
#include "SuOutlineTypes.h"
#include "SuOutlineView.h"
#include "SuIconNames.h"
#include "SuIcons.h"


QT_BEGIN_NAMESPACE

QCW_PLUGIN_IMPLEMENT(SuOutlineViewCreator, SuOutlineTypes::Outline)

QString SuOutlineViewCreator::defaultWindowTitle() const
{
    return tr("Outline");
}

QIcon SuOutlineViewCreator::defaultViewIcon() const
{
    return SuIcons::icon(SuIconNames::ViewOutline);
}

bool SuOutlineViewCreator::singleInstancePerWindow() const
{
    return true;
}

QcwView* SuOutlineViewCreator::doCreate(QWidget* parent, const QList<QVariant>& args)
{
    Q_UNUSED(args);

    auto* view = new SuOutlineView { parent };

    // The empty pair is the "no current editor outline" state; SuOutlineView switches to an
    // editor's models and back to this one.
    auto* source = new SuOutlineModel { view };
    auto* proxy = new SuOutlineProxyModel { view };
    proxy->setSourceModel(source);
    if (!view->setupUi(source, proxy, false, true, false))
    {
        delete view;
        return nullptr;
    }

    return view;
}

QT_END_NAMESPACE
