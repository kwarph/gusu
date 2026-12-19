// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuTextHighlight.h"
#include "SuTreeSitterLanguage.h"

QT_BEGIN_NAMESPACE

/**
 * @brief The Meson language data: grammar, curated queries and snapshot highlighting.
 *
 * @details The grammar is the vendored `tree-sitter-meson` v1.3.0. The upstream queries are
 * predicate-free, so the engine can use them directly; only the captures that do not match
 * gusu's generic vocabulary (`conditional`, `repeat`, `boolean`) are mapped here.
 */
const SuTreeSitterLanguage& suMesonTreeSitterLanguage();

/// Highlight spans for a Meson snapshot (diff/History), without constructing an editor.
SuTextHighlightSpans suMesonHighlightSnapshot(const QString& text);

QT_END_NAMESPACE
