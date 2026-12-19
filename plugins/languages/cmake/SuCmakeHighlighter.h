// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuTreeSitterHighlighter.h"

QT_BEGIN_NAMESPACE

/**
 * @class SuCmakeHighlighter
 * @brief The CMake highlighter: the tree-sitter engine plus the keyword arguments.
 *
 * @details PRIVATE, FILE_SET, HEADERS and the rest of the source-list vocabulary are plain
 * unquoted arguments; a predicate-free query cannot pick them out, so the language opts into
 * SuTreeSitterHighlighter::refineCaptureRole() and colors a capture whose text is one of the
 * keywords. Everything else keeps the query's role.
 */
class SuCmakeHighlighter : public SuTreeSitterHighlighter
{
public:
    SuCmakeHighlighter(QTextDocument* document, SuDocumentSyntax* syntax);

protected:
    SuHighlightRole
    refineCaptureRole(const QString& nodeType, const QString& text, SuHighlightRole role) const override;
};

QT_END_NAMESPACE
