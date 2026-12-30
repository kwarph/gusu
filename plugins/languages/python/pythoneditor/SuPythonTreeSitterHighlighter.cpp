// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuPythonTreeSitterHighlighter.h"

#include <QSet>

QT_BEGIN_NAMESPACE

namespace
{
const QSet<QString>& builtinFunctions()
{
    static const QSet<QString> values {
        QStringLiteral("abs"),          QStringLiteral("all"),        QStringLiteral("any"),
        QStringLiteral("ascii"),        QStringLiteral("bin"),        QStringLiteral("bool"),
        QStringLiteral("breakpoint"),   QStringLiteral("bytearray"),  QStringLiteral("bytes"),
        QStringLiteral("callable"),     QStringLiteral("chr"),        QStringLiteral("classmethod"),
        QStringLiteral("compile"),      QStringLiteral("complex"),    QStringLiteral("delattr"),
        QStringLiteral("dict"),         QStringLiteral("dir"),        QStringLiteral("divmod"),
        QStringLiteral("enumerate"),    QStringLiteral("eval"),       QStringLiteral("exec"),
        QStringLiteral("filter"),       QStringLiteral("float"),      QStringLiteral("format"),
        QStringLiteral("frozenset"),    QStringLiteral("getattr"),    QStringLiteral("globals"),
        QStringLiteral("hasattr"),      QStringLiteral("hash"),       QStringLiteral("help"),
        QStringLiteral("hex"),          QStringLiteral("id"),         QStringLiteral("input"),
        QStringLiteral("int"),          QStringLiteral("isinstance"), QStringLiteral("issubclass"),
        QStringLiteral("iter"),         QStringLiteral("len"),        QStringLiteral("list"),
        QStringLiteral("locals"),       QStringLiteral("map"),        QStringLiteral("max"),
        QStringLiteral("memoryview"),   QStringLiteral("min"),        QStringLiteral("next"),
        QStringLiteral("object"),       QStringLiteral("oct"),        QStringLiteral("open"),
        QStringLiteral("ord"),          QStringLiteral("pow"),        QStringLiteral("print"),
        QStringLiteral("property"),     QStringLiteral("range"),      QStringLiteral("repr"),
        QStringLiteral("reversed"),     QStringLiteral("round"),      QStringLiteral("set"),
        QStringLiteral("setattr"),      QStringLiteral("slice"),      QStringLiteral("sorted"),
        QStringLiteral("staticmethod"), QStringLiteral("str"),        QStringLiteral("sum"),
        QStringLiteral("super"),        QStringLiteral("tuple"),      QStringLiteral("type"),
        QStringLiteral("vars"),         QStringLiteral("zip"),        QStringLiteral("__import__"),
    };
    return values;
}

const QSet<QString>& builtinTypes()
{
    static const QSet<QString> values {
        QStringLiteral("bool"), QStringLiteral("bytearray"),  QStringLiteral("bytes"),     QStringLiteral("complex"),
        QStringLiteral("dict"), QStringLiteral("float"),      QStringLiteral("frozenset"), QStringLiteral("int"),
        QStringLiteral("list"), QStringLiteral("memoryview"), QStringLiteral("object"),    QStringLiteral("set"),
        QStringLiteral("str"),  QStringLiteral("tuple"),      QStringLiteral("type"),
    };
    return values;
}

bool isScreamingSnake(const QString& text)
{
    bool hasUpper = false;
    bool hasLower = false;
    for (const QChar character : text)
    {
        if (character.isUpper())
        {
            hasUpper = true;
        }
        else if (character.isLower())
        {
            hasLower = true;
        }
    }
    return hasUpper && !hasLower;
}
} // namespace

SuHighlightRole SuPythonTreeSitterHighlighter::refineCaptureRole(const QString& nodeType,
                                                                 const QString& text,
                                                                 SuHighlightRole role) const
{
    Q_UNUSED(nodeType)

    if (text.isEmpty())
    {
        return role;
    }
    if (role == SuHighlightRole::Function)
    {
        if (builtinFunctions().contains(text))
        {
            return SuHighlightRole::Builtin;
        }
        if (text.front().isUpper())
        {
            return SuHighlightRole::Type;
        }
    }
    if (role == SuHighlightRole::Type && builtinTypes().contains(text))
    {
        return SuHighlightRole::Builtin;
    }
    if (role == SuHighlightRole::Variable)
    {
        if (text == QLatin1String { "self" } || text == QLatin1String { "cls" })
        {
            return SuHighlightRole::Builtin;
        }
        if (isScreamingSnake(text))
        {
            return SuHighlightRole::Builtin;
        }
    }
    return role;
}

QT_END_NAMESPACE
