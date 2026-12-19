// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuCppOutlineProxyModel.h"

#include "SuCppOutlineFilters.h"
#include "SuCppOutlineModel.h"

QT_BEGIN_NAMESPACE

SuCppOutlineProxyModel::SuCppOutlineProxyModel(QObject* parent) :
    SuOutlineProxyModel { parent }
{
    setFilterItems(SuCppOutlineFilters::items());
}

void SuCppOutlineProxyModel::setSymbolModel(SuCppOutlineModel* model)
{
    mSymbols = model;
}

void SuCppOutlineProxyModel::doRefresh()
{
    if (mSymbols)
    {
        mSymbols->refresh();
    }
}

void SuCppOutlineProxyModel::onActiveChanged(bool active)
{
    if (mSymbols)
    {
        mSymbols->setActive(active);
    }
}

QT_END_NAMESPACE
