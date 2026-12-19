// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuCppOutlineDisplay.h"

#include <QStringList>

QT_BEGIN_NAMESPACE

namespace
{
// LSP SymbolKind values as clangd reports them.
constexpr int PropertyKind = 7;
constexpr int FieldKind = 8;
constexpr int ConstructorKind = 9;
constexpr int FunctionKind = 12;
constexpr int VariableKind = 13;
constexpr int ConstantKind = 14;
constexpr int OperatorKind = 25;

bool isCallableKind(int kind)
{
    return kind == 6 || kind == ConstructorKind || kind == FunctionKind || kind == OperatorKind;
}

bool isDataKind(int kind)
{
    return kind == PropertyKind || kind == FieldKind || kind == VariableKind || kind == ConstantKind;
}

/// A conversion operator has no written return type: its name is the type it converts to.
bool isConversionOperator(const QString& name)
{
    static const QString prefix = QStringLiteral("operator ");
    if (!name.startsWith(prefix))
    {
        return false;
    }

    const QString target = name.mid(prefix.size()).trimmed();
    return target != QStringLiteral("new") && target != QStringLiteral("new[]") && target != QStringLiteral("delete") &&
           target != QStringLiteral("delete[]");
}

struct FunctionType
{
    bool valid { false };
    QString parameters;
    QString qualifiers;
    QString returnType;
};

/**
 * Splits clang's function-type spelling "RET (PARAMS) [cv] [ref]" into its parts.
 *
 * The parameter list is the last balanced parenthesis group before the trailing qualifiers,
 * which keeps a return type that itself contains parentheses ("std::function<void (int)> ()")
 * intact. A detail that is not a function type ("int" for a field) comes back invalid.
 */
FunctionType splitFunctionType(const QString& detail)
{
    FunctionType result;
    QString text = detail.trimmed();
    if (text.isEmpty())
    {
        return result;
    }

    QStringList qualifiers;
    bool stripped = true;
    while (stripped && !text.isEmpty())
    {
        stripped = false;
        const QLatin1String tokens[] { QLatin1String("const"), QLatin1String("volatile"), QLatin1String("noexcept"),
                                       QLatin1String("&&"), QLatin1String("&") };
        for (const QLatin1String& token : tokens)
        {
            if (!text.endsWith(token))
            {
                continue;
            }

            const int cut = text.size() - token.size();
            if (cut <= 0)
            {
                continue;
            }

            const QChar before = text.at(cut - 1);
            const bool symbolToken = token == QLatin1String("&") || token == QLatin1String("&&");
            if (!before.isSpace() && !(symbolToken && before == QLatin1Char(')')))
            {
                continue;
            }

            qualifiers.prepend(token);
            text = text.left(cut).trimmed();
            stripped = true;
            break;
        }
    }

    if (!text.endsWith(QLatin1Char(')')))
    {
        return result;
    }

    int depth = 0;
    int open = -1;
    for (int index = text.size() - 1; index >= 0; --index)
    {
        const QChar character = text.at(index);
        if (character == QLatin1Char(')'))
        {
            ++depth;
        }
        else if (character == QLatin1Char('('))
        {
            --depth;
            if (depth == 0)
            {
                open = index;
                break;
            }
        }
    }

    if (open < 0)
    {
        return result;
    }

    result.valid = true;
    result.parameters = text.mid(open);
    result.returnType = text.left(open).trimmed();
    if (!qualifiers.isEmpty())
    {
        result.qualifiers = QStringLiteral(" ") + qualifiers.join(QLatin1Char(' '));
    }

    return result;
}
} // namespace

QString SuCppOutlineDisplay::text(int kind, const QString& name, const QString& detail)
{
    const QString trimmedDetail = detail.trimmed();

    if (isCallableKind(kind))
    {
        if (trimmedDetail.isEmpty())
        {
            // A destructor carries no detail; a constructor without one would be bare.
            return kind == ConstructorKind ? name + QStringLiteral("()") : name;
        }

        const FunctionType type = splitFunctionType(trimmedDetail);
        if (!type.valid)
        {
            return name;
        }

        const QString head = name + type.parameters + type.qualifiers;
        if (kind == ConstructorKind || isConversionOperator(name) || type.returnType.isEmpty())
        {
            return head;
        }

        return head + QStringLiteral(" : ") + type.returnType;
    }

    if (isDataKind(kind) && !trimmedDetail.isEmpty())
    {
        return name + QStringLiteral(" : ") + trimmedDetail;
    }

    return name;
}

QT_END_NAMESPACE
