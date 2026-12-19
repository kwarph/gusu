// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuTreeSitterLanguage.h"

QT_BEGIN_NAMESPACE

namespace
{
struct DefaultRole
{
    const char* capture;
    SuHighlightRole role;
};

constexpr DefaultRole kDefaultRoles[] = {
    { "comment", SuHighlightRole::Comment },
    { "string", SuHighlightRole::String },
    { "char", SuHighlightRole::String },
    { "escape", SuHighlightRole::String },
    { "number", SuHighlightRole::Number },
    { "keyword", SuHighlightRole::Keyword },
    { "type", SuHighlightRole::Type },
    { "function", SuHighlightRole::Function },
    { "field", SuHighlightRole::Field },
    { "property", SuHighlightRole::Field },
    { "variable", SuHighlightRole::Variable },
    { "constant", SuHighlightRole::Builtin },
    { "namespace", SuHighlightRole::Namespace },
    { "preproc", SuHighlightRole::Preprocessor },
    { "preprocessor", SuHighlightRole::Preprocessor },
    { "macro", SuHighlightRole::Macro },
    { "operator", SuHighlightRole::Operator },
};

SuHighlightRole defaultRole(const QString& capture)
{
    for (const DefaultRole& entry : kDefaultRoles)
    {
        if (capture == QLatin1String(entry.capture))
        {
            return entry.role;
        }
    }
    return SuHighlightRole::Normal;
}
} // namespace

SuHighlightRole suTreeSitterCaptureRole(const QString& capture, const QHash<QString, SuHighlightRole>& overrides)
{
    if (capture.isEmpty())
    {
        return SuHighlightRole::Normal;
    }

    if (const auto it = overrides.constFind(capture); it != overrides.cend())
    {
        return it.value();
    }
    if (const SuHighlightRole role = defaultRole(capture); role != SuHighlightRole::Normal)
    {
        return role;
    }

    // "type.builtin" and friends: peel dotted segments until a prefix is known.
    QString prefix = capture;
    while (true)
    {
        const int dot = prefix.lastIndexOf(QLatin1Char('.'));
        if (dot <= 0)
        {
            break;
        }
        prefix.truncate(dot);
        if (const auto it = overrides.constFind(prefix); it != overrides.cend())
        {
            return it.value();
        }
        if (const SuHighlightRole role = defaultRole(prefix); role != SuHighlightRole::Normal)
        {
            return role;
        }
    }

    return SuHighlightRole::Normal;
}

QT_END_NAMESPACE
