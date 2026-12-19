// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuOutlineProxyModel.h"

#include <QPointer>

QT_BEGIN_NAMESPACE

class SuMarkdownEditor;
class SuMarkdownOutlineModel;

/**
 * @class SuMarkdownOutlineProxyModel
 * @brief The Outline model the Markdown editor hands to the Outline view.
 *
 * @details It rebuilds the heading rows from the editor's current text when the Outline attaches,
 * and the editor triggers the same rebuild, debounced, while the model is active.
 */
class SuMarkdownOutlineProxyModel : public SuOutlineProxyModel
{
    Q_OBJECT
public:
    explicit SuMarkdownOutlineProxyModel(QObject* parent = nullptr);

    void setSymbolModel(SuMarkdownOutlineModel* model);
    void setEditor(SuMarkdownEditor* editor);
    bool isActive() const;

protected:
    void doRefresh() override;
    void onActiveChanged(bool active) override;

private:
    QPointer<SuMarkdownOutlineModel> mSymbols;
    QPointer<SuMarkdownEditor> mEditor;
    bool mActive { false };
};

QT_END_NAMESPACE
