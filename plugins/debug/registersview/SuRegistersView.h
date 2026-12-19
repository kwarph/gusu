// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuTableView.h"

QT_BEGIN_NAMESPACE

class QTableView;
class SuRegistersModel;

/**
 * @class SuRegistersView
 * @brief The Registers panel: a flat SuTableView over SuRegistersModel.
 *
 * @details Registers have no hierarchy in the projection, so a table is enough and avoids the
 * indentation/expansion affordances of the Variables tree. The model and its proxy are created
 * by the view creator; this class only follows the debug session and configures the columns.
 */
class SuRegistersView : public SuTableView
{
    Q_OBJECT
public:
    explicit SuRegistersView(QWidget* parent = nullptr);
    ~SuRegistersView() override;

protected:
    bool postSetupUi() override;
    void retranslateUi() override;

private:
    void attachService();
    void attachSession();

private:
    SuRegistersModel* mModel { nullptr };
};

QT_END_NAMESPACE
