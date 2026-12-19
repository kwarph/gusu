// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuProjectCreatingPanel.h"

QT_BEGIN_NAMESPACE

/// The Rust project panel only needs the shared name/directory fields.
class SuRustProjectCreatingPanel : public SuProjectCreatingPanel
{
public:
    explicit SuRustProjectCreatingPanel(SuProjectCreator* creator, QWidget* parent = nullptr);
};

QT_END_NAMESPACE
