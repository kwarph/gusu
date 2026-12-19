// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuProjectIncludeSync.h"

QT_BEGIN_NAMESPACE

/// C/C++ implementation of SuProjectIncludeSync: rewrites includes after a header move.
class SuCppIncludeSync : public SuProjectIncludeSync
{
public:
    void pathsMoved(const QString& oldPath, const QString& newPath) override;
};

QT_END_NAMESPACE
