// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuOutlineProxyModel.h"

#include <QPointer>

QT_BEGIN_NAMESPACE

class SuCppOutlineModel;

/**
 * @class SuCppOutlineProxyModel
 * @brief The C/C++ Outline model the editor hands to the Outline view.
 *
 * @details It adds the C++ filter list to the generic proxy and forwards the view's attach and
 * refresh calls to the source model that actually asks clangd. The source model is not owned by
 * the proxy's public contract; the editor keeps both alive.
 */
class SuCppOutlineProxyModel : public SuOutlineProxyModel
{
    Q_OBJECT

public:
    explicit SuCppOutlineProxyModel(QObject* parent = nullptr);

    /// The source model whose requests this proxy forwards; not owned.
    void setSymbolModel(SuCppOutlineModel* model);

protected:
    void doRefresh() override;
    void onActiveChanged(bool active) override;

private:
    QPointer<SuCppOutlineModel> mSymbols;
};

QT_END_NAMESPACE
