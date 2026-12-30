// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuTreeSitterHighlighter.h"

QT_BEGIN_NAMESPACE

/**
 * @class SuRustTreeSitterHighlighter
 * @brief The Rust tree-sitter highlighter with the value conventions the grammar cannot know.
 *
 * @details The curated query is predicate-free, so it cannot express upstream's rules for
 * uppercase constants and constructors. This refinement restores the conventional Rust
 * reading: an identifier that starts with an uppercase letter is a constant/constructor
 * (Builtin) when it is used as a value or a callee, while type positions are already captured
 * as type_identifier by the query.
 */
class SuRustTreeSitterHighlighter : public SuTreeSitterHighlighter
{
    Q_OBJECT
public:
    using SuTreeSitterHighlighter::SuTreeSitterHighlighter;

protected:
    SuHighlightRole
    refineCaptureRole(const QString& nodeType, const QString& text, SuHighlightRole role) const override;
};

QT_END_NAMESPACE
