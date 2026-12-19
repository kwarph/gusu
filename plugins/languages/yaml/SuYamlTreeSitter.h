// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuTextHighlight.h"
#include "SuTreeSitterLanguage.h"

QT_BEGIN_NAMESPACE

/**
 * @brief The YAML language data: grammar, curated queries and snapshot highlighting.
 *
 * @details The grammar is the vendored `tree-sitter-yaml` v0.7.2 (MIT), built with the core
 * schema. No language service or schema validation is attached.
 */
const SuTreeSitterLanguage& suYamlTreeSitterLanguage();

/// Highlight spans for a YAML snapshot (diff/History), without constructing an editor.
SuTextHighlightSpans suYamlHighlightSnapshot(const QString& text);

QT_END_NAMESPACE
