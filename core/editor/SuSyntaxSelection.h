// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"

#include <optional>

QT_BEGIN_NAMESPACE

class SuSyntaxTree;

/**
 * @struct SuSelectionRange
 * @brief A UTF-16 document range produced by the syntax-selection helpers.
 */
struct SuSelectionRange
{
    int start { 0 };
    int end { 0 };
};

/**
 * @brief The next structural selection enclosing @p start / @p end.
 *
 * @details Finds the smallest named tree-sitter node containing the whole range and walks to
 * its parent while the parent has exactly the same range. This gives a word -> expression ->
 * statement -> block -> function ladder. Returns nullopt when the tree is unavailable, the
 * range is invalid, or the selection is already the root.
 */
GUSU_EXPORT std::optional<SuSelectionRange> suExpandedSelection(const SuSyntaxTree& tree, int start, int end);

/**
 * @brief The content between the pair of delimiters at @p position.
 *
 * @details @p position is the UTF-16 position of the clicked `{`, `}`, `[`, `]`, `(`, `)`,
 * `"`, `'` or backtick. The helper looks for the delimiter as a direct child of a tree-sitter
 * node and selects the range between it and its matching sibling. Using the parse tree means
 * brackets inside strings/comments and Rust lifetimes or digit separators are not treated as
 * pairs. Returns nullopt when no matching pair with non-empty content is found.
 */
GUSU_EXPORT std::optional<SuSelectionRange> suPairContentSelection(const SuSyntaxTree& tree, int position);

QT_END_NAMESPACE
