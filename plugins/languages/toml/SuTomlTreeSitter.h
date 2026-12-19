// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuTextHighlight.h"
#include "SuTreeSitterLanguage.h"

QT_BEGIN_NAMESPACE

/**
 * @brief The TOML language data: grammar, curated queries and snapshot highlighting.
 *
 * @details The grammar is the vendored `tree-sitter-toml` v0.7.0 (MIT). The curated
 * highlights and folds live in `treesitter/toml`; captures that do not match gusu's generic
 * vocabulary (`boolean`) are mapped here.
 */
const SuTreeSitterLanguage& suTomlTreeSitterLanguage();

/// Highlight spans for a TOML snapshot (diff/History), without constructing an editor.
SuTextHighlightSpans suTomlHighlightSnapshot(const QString& text);

QT_END_NAMESPACE
