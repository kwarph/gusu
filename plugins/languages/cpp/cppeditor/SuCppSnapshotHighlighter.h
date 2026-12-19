// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuTextHighlight.h"

#include <QString>

QT_BEGIN_NAMESPACE

/**
 * @brief Highlights a C/C++ text snapshot with the editor's engine choice.
 *
 * @details The same selection as SuCppEditor::installHighlighter(): tree-sitter while the
 * grammar, size cap and query accept the text, the lexical fallback otherwise. Consumers with
 * text but no editor instance use it: the syntax-highlight provider behind the diff view, and
 * the editor's own fold-preview tooltip. Only the roles leave the call, so the caller owns the
 * theme and the layout.
 */
SuTextHighlightSpans suCppHighlightSnapshot(const QString& text);

QT_END_NAMESPACE
