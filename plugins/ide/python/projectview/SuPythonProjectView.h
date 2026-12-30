// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuProjectView.h"

QT_BEGIN_NAMESPACE

class SuPythonProjectView : public SuProjectView
{
public:
    explicit SuPythonProjectView(QWidget* parent = nullptr);

private:
    void installBuildActions();

    bool mBuildActionsInstalled { false };
};

QT_END_NAMESPACE
