// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuRustHighlighter.h"

QT_BEGIN_NAMESPACE

SuHighlightRole SuRustHighlighter::refineCaptureRole(const QString& nodeType,
                                                     const QString& text,
                                                     SuHighlightRole role) const
{
    Q_UNUSED(nodeType)

    if (text.isEmpty() || !text.front().isUpper())
    {
        return role;
    }

    if (role == SuHighlightRole::Variable || role == SuHighlightRole::Function)
    {
        // Rust conventions: SCREAMING_SNAKE_CASE constants and CamelCase enum variants /
        // constructors are values, not local variables or methods.
        return SuHighlightRole::Builtin;
    }

    return role;
}

QT_END_NAMESPACE
