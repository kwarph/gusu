// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuTreeSitterHighlighter.h"

QT_BEGIN_NAMESPACE

/**
 * @class SuCppTreeSitterHighlighter
 * @brief The C++ tree-sitter highlighter with the capture refinements the grammar cannot know.
 *
 * @details The C++ grammar has no symbol table: an identifier before `::` is a
 * `namespace_identifier` even when it is a class (`QAnyStringView::toQChar`), and error
 * recovery can leave a keyword in an identifier/type slot. The refinement applies the
 * conventional uppercase-class heuristic to qualified names and restores keyword roles by
 * value, while leaving lowercase namespaces (`std::`) as namespaces.
 */
class GUSU_EXPORT SuCppTreeSitterHighlighter : public SuTreeSitterHighlighter
{
    Q_OBJECT
public:
    using SuTreeSitterHighlighter::SuTreeSitterHighlighter;

protected:
    SuHighlightRole
    refineCaptureRole(const QString& nodeType, const QString& text, SuHighlightRole role) const override;
};

QT_END_NAMESPACE
