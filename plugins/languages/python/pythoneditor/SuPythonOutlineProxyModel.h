// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuOutlineProxyModel.h"

QT_BEGIN_NAMESPACE

class SuPythonEditor;
class SuPythonOutlineModel;

/**
 * @class SuPythonOutlineProxyModel
 * @brief Connects the generic Outline proxy to SuPythonOutlineModel and the editor.
 *
 * @details The proxy owns activation: the view calls refresh() when it shows the Outline and
 * setActive() when it attaches/detaches, and this class forwards both to the syntax-tree model.
 * No filters are offered in the first Python iteration.
 */
class SuPythonOutlineProxyModel : public SuOutlineProxyModel
{
    Q_OBJECT
public:
    explicit SuPythonOutlineProxyModel(QObject* parent = nullptr);

    void setSymbolModel(SuPythonOutlineModel* model);
    void setEditor(SuPythonEditor* editor);

protected:
    void doRefresh() override;
    void onActiveChanged(bool active) override;

private:
    SuPythonOutlineModel* mSymbols { nullptr };
    SuPythonEditor* mEditor { nullptr };
};

QT_END_NAMESPACE
