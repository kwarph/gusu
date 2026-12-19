// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuTextHighlight.h"
#include "SuTreeSitterLanguage.h"

QT_BEGIN_NAMESPACE

/**
 * @brief The SQL language data: grammar, curated queries and snapshot highlighting.
 *
 * @details The grammar is the vendored `tree-sitter-sql` v0.3.13 (MIT), a PostgreSQL-oriented
 * grammar that also accepts the common DDL/DML shared by SQLite and MySQL. The highlights query
 * is upstream; capture names it uses beyond the shared vocabulary are mapped here so attributes,
 * storage classes, conditionals, booleans, parameters and floats get an editor role. Folds are
 * statement/block/column-list/subquery ranges plus SQL comment paragraphs.
 */
const SuTreeSitterLanguage& suSqlTreeSitterLanguage();

/// Highlight spans for a SQL snapshot (diff/History), without constructing an editor.
SuTextHighlightSpans suSqlHighlightSnapshot(const QString& text);

QT_END_NAMESPACE
