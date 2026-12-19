// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"

#include <QString>

QT_BEGIN_NAMESPACE

class QPalette;

/**
 * @class SuMarkdownPreviewStyle
 * @brief The GitHub-like CSS used by the Markdown preview.
 *
 * @details The stylesheet is generated from the preview palette (body background, GitHub-like
 * light/dark text, border, link and code-tint colors). It targets litehtml's CSS subset: no CSS
 * custom properties, no grid, and only widely supported selectors/properties. Palette changes
 * are reflected by regenerating and re-applying the stylesheet.
 */
class GUSU_EXPORT SuMarkdownPreviewStyle
{
public:
    SuMarkdownPreviewStyle() = delete;

    /// Returns the complete user stylesheet for @p palette.
    static QString styleSheet(const QPalette& palette);
};

QT_END_NAMESPACE
