// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuMarkdownOutlineProxyModel.h"

#include "SuMarkdownEditor.h"
#include "SuMarkdownOutlineModel.h"

QT_BEGIN_NAMESPACE

SuMarkdownOutlineProxyModel::SuMarkdownOutlineProxyModel(QObject* parent) :
    SuOutlineProxyModel { parent }
{
}

void SuMarkdownOutlineProxyModel::setSymbolModel(SuMarkdownOutlineModel* model)
{
    mSymbols = model;
}

void SuMarkdownOutlineProxyModel::setEditor(SuMarkdownEditor* editor)
{
    mEditor = editor;
}

bool SuMarkdownOutlineProxyModel::isActive() const
{
    return mActive;
}

void SuMarkdownOutlineProxyModel::doRefresh()
{
    if (mSymbols && mEditor)
    {
        mSymbols->rebuild(mEditor->text(), mEditor->parsedMarkdown());
    }
}

void SuMarkdownOutlineProxyModel::onActiveChanged(bool active)
{
    mActive = active;
    if (active)
    {
        doRefresh();
    }
}

QT_END_NAMESPACE
