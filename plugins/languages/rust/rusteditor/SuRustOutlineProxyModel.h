// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuOutlineProxyModel.h"

QT_BEGIN_NAMESPACE

class SuRustEditor;
class SuRustOutlineModel;

/**
 * @class SuRustOutlineProxyModel
 * @brief Connects the generic Outline proxy to SuRustOutlineModel and the editor.
 *
 * @details The proxy owns activation: the view calls refresh() when it shows the Outline and
 * setActive() when it attaches/detaches, and this class forwards both to the syntax-tree model.
 * No filters are offered in the first Rust iteration.
 */
class SuRustOutlineProxyModel : public SuOutlineProxyModel
{
    Q_OBJECT
public:
    explicit SuRustOutlineProxyModel(QObject* parent = nullptr);

    void setSymbolModel(SuRustOutlineModel* model);
    void setEditor(SuRustEditor* editor);

protected:
    void doRefresh() override;
    void onActiveChanged(bool active) override;

private:
    SuRustOutlineModel* mSymbols { nullptr };
    SuRustEditor* mEditor { nullptr };
};

QT_END_NAMESPACE
