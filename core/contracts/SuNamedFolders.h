// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <QLatin1String>

QT_BEGIN_NAMESPACE

// These named folders never be removed from SuPerspectives
struct SuNamedFolders
{
    static constexpr QLatin1String Central { "Central" };
    static constexpr QLatin1String Left { "Left" };
    static constexpr QLatin1String Right { "Right" };
    static constexpr QLatin1String Bottom { "Bottom" };
    static constexpr QLatin1String LeftBottom { "LeftBottom" };
    static constexpr QLatin1String BottomRight { "BottomRight" };
    static constexpr QLatin1String Editors { Central };
};

QT_END_NAMESPACE
