// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuDiffService.h"
#include "SuService.h"

QT_BEGIN_NAMESPACE

/// Opens a generic diff view in the origin's window; registered Eager by the gsdiffview plugin.
class SuDiffServiceImpl : public SuDiffService, public SuService
{
public:
    QString serviceName() const override;

    bool showDiff(QWidget* origin, const SuDiffSide& left, const SuDiffSide& right, const QString& title = {}) override;
};

QT_END_NAMESPACE
