// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuOutlineProxyModel.h"

QT_BEGIN_NAMESPACE

class SuSqlEditor;
class SuSqlOutlineModel;

/**
 * @class SuSqlOutlineProxyModel
 * @brief Connects the generic Outline proxy to SuSqlOutlineModel and its editor.
 */
class SuSqlOutlineProxyModel : public SuOutlineProxyModel
{
    Q_OBJECT
public:
    explicit SuSqlOutlineProxyModel(QObject* parent = nullptr);

    void setSymbolModel(SuSqlOutlineModel* model);
    void setEditor(SuSqlEditor* editor);

protected:
    void doRefresh() override;
    void onActiveChanged(bool active) override;

private:
    SuSqlOutlineModel* mSymbols { nullptr };
    SuSqlEditor* mEditor { nullptr };
};

QT_END_NAMESPACE
