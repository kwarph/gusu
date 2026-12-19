// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuTextHighlight.h"
#include "SuTreeSitterLanguage.h"

#include <QString>

QT_BEGIN_NAMESPACE

/**
 * @brief The CMake tree-sitter language data.
 *
 * @details Grammar, the curated highlights and the upstream folds query (both plugin
 * resources), the 128 KiB cap and no source normalizer. The queries are loaded lazily, so a
 * deployment without the resource still parses (the editor then shows no colors).
 */
const SuTreeSitterLanguage& suCmakeTreeSitterLanguage();

/**
 * @brief Highlights a CMake text snapshot with the editor's engine.
 *
 * @details Used by SuSyntaxHighlightProvider (the diff view's CMake files) and by the fold
 * preview tooltip. There is no lexical fallback: the tree-sitter engine is the only coloring
 * engine for CMake, so a text over the cap returns no spans.
 */
SuTextHighlightSpans suCmakeHighlightSnapshot(const QString& text);

QT_END_NAMESPACE
