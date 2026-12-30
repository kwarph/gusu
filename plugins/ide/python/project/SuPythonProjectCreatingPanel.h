// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuProjectCreatingPanel.h"

QT_BEGIN_NAMESPACE

/// The Python project panel only needs the shared name/directory fields.
class SuPythonProjectCreatingPanel : public SuProjectCreatingPanel
{
public:
    explicit SuPythonProjectCreatingPanel(SuProjectCreator* creator, QWidget* parent = nullptr);
};

QT_END_NAMESPACE
