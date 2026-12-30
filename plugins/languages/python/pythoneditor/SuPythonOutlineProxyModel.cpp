// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuPythonOutlineProxyModel.h"

#include "SuPythonEditor.h"
#include "SuPythonOutlineModel.h"

QT_BEGIN_NAMESPACE

SuPythonOutlineProxyModel::SuPythonOutlineProxyModel(QObject* parent) :
    SuOutlineProxyModel { parent }
{
}

void SuPythonOutlineProxyModel::setSymbolModel(SuPythonOutlineModel* model)
{
    mSymbols = model;
}

void SuPythonOutlineProxyModel::setEditor(SuPythonEditor* editor)
{
    mEditor = editor;
}

void SuPythonOutlineProxyModel::doRefresh()
{
    if (mSymbols && mEditor)
    {
        mSymbols->refresh();
    }
}

void SuPythonOutlineProxyModel::onActiveChanged(bool active)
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
