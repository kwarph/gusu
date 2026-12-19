// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuSqlOutlineProxyModel.h"

#include "SuSqlEditor.h"
#include "SuSqlOutlineModel.h"

QT_BEGIN_NAMESPACE

SuSqlOutlineProxyModel::SuSqlOutlineProxyModel(QObject* parent) :
    SuOutlineProxyModel { parent }
{
}

void SuSqlOutlineProxyModel::setSymbolModel(SuSqlOutlineModel* model)
{
    mSymbols = model;
}

void SuSqlOutlineProxyModel::setEditor(SuSqlEditor* editor)
{
    mEditor = editor;
}

void SuSqlOutlineProxyModel::doRefresh()
{
    if (mSymbols && mEditor)
    {
        mSymbols->refresh();
    }
}

void SuSqlOutlineProxyModel::onActiveChanged(bool active)
{
    if (mSymbols)
    {
        mSymbols->setActive(active);
        if (active && mEditor)
        {
            mSymbols->refresh();
        }
    }
}

QT_END_NAMESPACE
