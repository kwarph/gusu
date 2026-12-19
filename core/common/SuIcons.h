// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"

#include <QColor>
#include <QIcon>
#include <QPixmap>
#include <QSize>
#include <QString>

QT_BEGIN_NAMESPACE

/**
 * @struct SuIcons
 * @brief Bundled codicon SVG icons, colored from the application palette.
 *
 * @details The codicons shipped with Visual Studio Code (license: CC-BY-4.0, see
 * `core/resources/icons/codicons/README.md`) are compiled into the core library under
 * `:/gusu/icons/codicons/<name>.svg`. Icons deliberately do not depend on the desktop icon
 * theme: the same names resolve on every platform, and the glyphs follow QPalette instead of
 * the icon theme, so light/dark switching keeps working without reloading anything.
 *
 * Normal and active icons use QPalette::WindowText mixed slightly towards QPalette::Window
 * (line art reads as harsh black on light palettes and harsh white on dark ones); disabled
 * icons use the disabled WindowText, selected icons use QPalette::HighlightedText.
 *
 * Icons are rasterized per requested size and device pixel ratio, then cached. A QIcon
 * obtained before a palette change still follows the new palette, because the color is
 * resolved at paint time.
 *
 * All functions must be called on the GUI thread.
 */
struct GUSU_EXPORT SuIcons
{
    /**
     * @brief Returns the icon @p name, a codicon file name such as `folder-opened`.
     *
     * @details Any file under `:/gusu/icons/codicons` can be requested by its stem; the
     * names used by gusu itself are listed in @ref SuIconNames. An unknown name renders a
     * placeholder box and logs a warning instead of silently yielding an empty icon.
     */
    static QIcon icon(const QString& name);

    /**
     * @brief Returns @p name rendered with an explicit @p color, independent of the palette.
     *
     * @details Used by the Problems panel, where severity icons carry the same fixed colors as
     * the editor gutter. The engine renders at the requested device pixel ratio and caches per
     * name and color; light/dark palette changes do not affect the result.
     */
    static QIcon icon(const QString& name, const QColor& color);

    /**
     * @brief Renders @p name in an explicit @p color, independent of the palette.
     *
     * @details Diagnostics use a small set of fixed severity colors that must not follow the
     * light/dark palette. Unlike icon(), the glyph is tinted with @p color (alpha included) and
     * the result is cached per name, color, logical size and device pixel ratio. An unknown
     * name renders the same visible placeholder as icon().
     *
     * @param name Codicon file stem, for example `error-compact`.
     * @param color Opaque or translucent tint.
     * @param size Logical (device-independent) size.
     * @param devicePixelRatio Render scale; pass the painter's device ratio.
     */
    static QPixmap pixmap(const QString& name, const QColor& color, const QSize& size, qreal devicePixelRatio = 1.0);

    /// Returns true if the bundled icon @p name exists.
    static bool contains(const QString& name);

    /// Returns the resource path of @p name, e.g. `:/gusu/icons/codicons/build.svg`.
    static QString resourcePath(const QString& name);
};

QT_END_NAMESPACE
