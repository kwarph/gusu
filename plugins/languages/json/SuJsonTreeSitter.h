// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuTextHighlight.h"
#include "SuTreeSitterLanguage.h"

QT_BEGIN_NAMESPACE

/**
 * @brief The JSON language data: grammar, curated queries and snapshot highlighting.
 *
 * @details The grammar is the vendored `tree-sitter-json` v0.24.8 (MIT). No language service
 * or semantic validation is attached; JSONC comments are parsed so existing files with
 * comments still highlight cleanly.
 */
const SuTreeSitterLanguage& suJsonTreeSitterLanguage();

/// Highlight spans for a JSON snapshot (diff/History), without constructing an editor.
SuTextHighlightSpans suJsonHighlightSnapshot(const QString& text);

QT_END_NAMESPACE
