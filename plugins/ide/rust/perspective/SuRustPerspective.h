// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuPerspective.h"

QT_BEGIN_NAMESPACE

class SuRustPerspective : public SuPerspective
{
    Q_OBJECT
public:
    explicit SuRustPerspective(QcwWindow* window);

    void createInitialLayout() override;

private:
    /// Seeds the splitter sizes once the perspective has a valid geometry.
    void applyInitialSizes();
};

QT_END_NAMESPACE
