// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuTextHighlight.h"
#include "SuTreeSitterLanguage.h"

QT_BEGIN_NAMESPACE

/**
 * @brief The CSS language data: grammar, curated queries and snapshot highlighting.
 *
 * @details The grammar is the vendored `tree-sitter-css` v0.25.0 (MIT). It handles CSS; SCSS and
 * Less are deliberately not claimed. No language service, validation or formatting is attached.
 */
const SuTreeSitterLanguage& suCssTreeSitterLanguage();

/// Highlight spans for a CSS snapshot (diff/History), without constructing an editor.
SuTextHighlightSpans suCssHighlightSnapshot(const QString& text);

QT_END_NAMESPACE
