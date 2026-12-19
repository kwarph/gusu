// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuTextHighlight.h"
#include "SuTreeSitterLanguage.h"

QT_BEGIN_NAMESPACE

/**
 * @brief The shell language data: grammar, curated queries and snapshot highlighting.
 *
 * @details The grammar is the vendored `tree-sitter-bash` v0.25.1 (MIT). It covers POSIX shell
 * and Bash syntax; Fish is not claimed. No shell language service, execution or shellcheck is
 * attached.
 */
const SuTreeSitterLanguage& suShellTreeSitterLanguage();

/// Highlight spans for a shell snapshot (diff/History), without constructing an editor.
SuTextHighlightSpans suShellHighlightSnapshot(const QString& text);

QT_END_NAMESPACE
