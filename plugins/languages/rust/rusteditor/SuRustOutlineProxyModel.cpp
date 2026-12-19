// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuRustOutlineProxyModel.h"

#include "SuRustEditor.h"
#include "SuRustOutlineModel.h"

QT_BEGIN_NAMESPACE

SuRustOutlineProxyModel::SuRustOutlineProxyModel(QObject* parent) :
    SuOutlineProxyModel { parent }
{
}

void SuRustOutlineProxyModel::setSymbolModel(SuRustOutlineModel* model)
{
    mSymbols = model;
}

void SuRustOutlineProxyModel::setEditor(SuRustEditor* editor)
{
    mEditor = editor;
}

void SuRustOutlineProxyModel::doRefresh()
{
    if (mSymbols && mEditor)
    {
        mSymbols->refresh();
    }
}

void SuRustOutlineProxyModel::onActiveChanged(bool active)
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
