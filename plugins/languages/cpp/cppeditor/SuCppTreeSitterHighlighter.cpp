// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuCppTreeSitterHighlighter.h"

#include "SuCppHighlighter.h"

QT_BEGIN_NAMESPACE

SuHighlightRole
SuCppTreeSitterHighlighter::refineCaptureRole(const QString& nodeType, const QString& text, SuHighlightRole role) const
{
    // The grammar names any qualifier before `::` a namespace. C++ convention makes the
    // uppercase spellings classes (QAnyStringView::toQChar) and the lowercase ones namespaces
    // (std::size_t); this is the same symbol-table gap the curated query already documents.
    if (nodeType == QLatin1String("namespace_identifier") && !text.isEmpty() && text.front().isUpper())
    {
        return SuHighlightRole::Type;
    }

    // Error recovery may put a keyword in an identifier or type slot, for example after an
    // unknown macro. Text is the only reliable signal in that case.
    if ((nodeType == QLatin1String("identifier") || nodeType == QLatin1String("type_identifier")) &&
        suCppIsKeyword(text))
    {
        return SuHighlightRole::Keyword;
    }

    return role;
}

QT_END_NAMESPACE
