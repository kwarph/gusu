// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuCmakeOutlineProxyModel.h"

#include "SuCmakeEditor.h"
#include "SuCmakeOutlineModel.h"

QT_BEGIN_NAMESPACE

SuCmakeOutlineProxyModel::SuCmakeOutlineProxyModel(QObject* parent) :
    SuOutlineProxyModel { parent }
{
}

void SuCmakeOutlineProxyModel::setSymbolModel(SuCmakeOutlineModel* model)
{
    mSymbols = model;
}

void SuCmakeOutlineProxyModel::setEditor(SuCmakeEditor* editor)
{
    mEditor = editor;
}

bool SuCmakeOutlineProxyModel::isActive() const
{
    return mActive;
}

void SuCmakeOutlineProxyModel::doRefresh()
{
    if (mSymbols && mEditor)
    {
        mSymbols->rebuild(mEditor->parsedFileModel());
    }
}

void SuCmakeOutlineProxyModel::onActiveChanged(bool active)
{
    mActive = active;
    if (active)
    {
        doRefresh();
    }
}

QT_END_NAMESPACE
