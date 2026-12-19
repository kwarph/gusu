// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuTreeSitterLanguage.h"

QT_BEGIN_NAMESPACE

/**
 * @brief The tree-sitter language data for Rust.
 *
 * @details Vendored tree-sitter-rust v0.24.2 (ABI 15), the curated predicate-free highlights
 * and folds queries, and the capture overrides this grammar needs: macro names use the Macro
 * role, attributes the Preprocessor role, and lifetimes/labels the Type role. Value-based
 * rules (uppercase constants, constructors) are applied by SuRustHighlighter through
 * refineCaptureRoles; the engine evaluates no predicates.
 *
 * There is no lexical fallback: raw strings, byte strings and nested block comments make a
 * hand-written Rust lexer a second parser. A document above the default 128 KiB cap stays
 * plain text and gets no folds or Outline.
 */
const SuTreeSitterLanguage& suRustTreeSitterLanguage();

QT_END_NAMESPACE
