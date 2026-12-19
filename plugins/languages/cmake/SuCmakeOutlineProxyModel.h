// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuOutlineProxyModel.h"

#include <QPointer>

QT_BEGIN_NAMESPACE

class SuCmakeEditor;
class SuCmakeOutlineModel;

/**
 * @class SuCmakeOutlineProxyModel
 * @brief The Outline model the CMake editor hands to the Outline view.
 *
 * @details It forwards the view's refresh/attach calls to the source model, which rebuilds from
 * the editor's current text. The editor triggers the same rebuild, debounced, while the model is
 * active.
 */
class SuCmakeOutlineProxyModel : public SuOutlineProxyModel
{
    Q_OBJECT
public:
    explicit SuCmakeOutlineProxyModel(QObject* parent = nullptr);

    /// The source model this proxy shows; not owned.
    void setSymbolModel(SuCmakeOutlineModel* model);

    /// The editor whose text is parsed; not owned.
    void setEditor(SuCmakeEditor* editor);

    /// True while the Outline view shows this model.
    bool isActive() const;

protected:
    void doRefresh() override;
    void onActiveChanged(bool active) override;

private:
    QPointer<SuCmakeOutlineModel> mSymbols;
    QPointer<SuCmakeEditor> mEditor;
    bool mActive { false };
};

QT_END_NAMESPACE
