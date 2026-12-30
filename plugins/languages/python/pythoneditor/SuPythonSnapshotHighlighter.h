// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuTextHighlight.h"

#include <QString>

QT_BEGIN_NAMESPACE

/**
 * @brief Highlights a Python text snapshot with the editor's engine.
 *
 * @details Used by the syntax-highlight provider behind the diff view and by the editor's
 * fold-preview tooltip. Above the language cap, or when the grammar/query is unavailable, the
 * snapshot falls back to the lexical SuPythonHighlighter.
 */
SuTextHighlightSpans suPythonHighlightSnapshot(const QString& text);

QT_END_NAMESPACE
