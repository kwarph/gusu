// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuTreeSitterLanguage.h"

QT_BEGIN_NAMESPACE

/**
 * @brief The tree-sitter language data for Python.
 *
 * @details Vendored tree-sitter-python v0.24.2 (ABI 15), the curated predicate-free highlights
 * and folds queries, and the capture overrides this grammar needs: macro names use the Macro
 * role, attributes the Preprocessor role, and lifetimes/labels the Type role. Value-based
 * rules (uppercase constants, constructors) are applied by SuPythonHighlighter through
 * refineCaptureRoles; the engine evaluates no predicates.
 *
 * A document above the default 128 KiB cap has no tree and gets no folds or Outline; the
 * editor and snapshot highlighter use the lexical fallback instead.
 */
const SuTreeSitterLanguage& suPythonTreeSitterLanguage();

QT_END_NAMESPACE
