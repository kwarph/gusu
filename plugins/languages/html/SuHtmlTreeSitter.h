// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuTextHighlight.h"
#include "SuTreeSitterLanguage.h"

QT_BEGIN_NAMESPACE

/**
 * @brief The HTML language data: grammar, curated queries and snapshot highlighting.
 *
 * @details The grammar is the vendored `tree-sitter-html` v0.23.2 (MIT). Script and style bodies
 * stay raw text; there is no embedded CSS/JS or browser preview. No HTML language service or
 * validation is attached.
 */
const SuTreeSitterLanguage& suHtmlTreeSitterLanguage();

/// Highlight spans for an HTML snapshot (diff/History), without constructing an editor.
SuTextHighlightSpans suHtmlHighlightSnapshot(const QString& text);

QT_END_NAMESPACE
