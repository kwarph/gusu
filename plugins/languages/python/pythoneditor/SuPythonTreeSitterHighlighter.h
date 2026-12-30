// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuTreeSitterHighlighter.h"

QT_BEGIN_NAMESPACE

/**
 * @class SuPythonTreeSitterHighlighter
 * @brief The Python tree-sitter highlighter with the value conventions the grammar cannot know.
 *
 * @details The curated query is predicate-free. This refinement restores the conventional Python
 * reading: builtin functions and types (print, len, int, ...) become Builtin, uppercase callees
 * are classes (Type), `self`/`cls` and SCREAMING_SNAKE_CASE identifiers are Builtin values.
 */
class SuPythonTreeSitterHighlighter : public SuTreeSitterHighlighter
{
    Q_OBJECT
public:
    using SuTreeSitterHighlighter::SuTreeSitterHighlighter;

protected:
    SuHighlightRole
    refineCaptureRole(const QString& nodeType, const QString& text, SuHighlightRole role) const override;
};

QT_END_NAMESPACE
