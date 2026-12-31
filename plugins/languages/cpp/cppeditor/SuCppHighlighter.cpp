// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuCppHighlighter.h"

#include <QSet>
#include <QString>

QT_BEGIN_NAMESPACE

namespace
{
constexpr int BlockCommentState = 1;
constexpr int RawDelimiterLimit = 16;

const QSet<QString>& keywords()
{
    static const QSet<QString> values {
        QStringLiteral("alignas"),
        QStringLiteral("alignof"),
        QStringLiteral("and"),
        QStringLiteral("and_eq"),
        QStringLiteral("asm"),
        QStringLiteral("auto"),
        QStringLiteral("bitand"),
        QStringLiteral("bitor"),
        QStringLiteral("break"),
        QStringLiteral("case"),
        QStringLiteral("catch"),
        QStringLiteral("class"),
        QStringLiteral("co_await"),
        QStringLiteral("co_return"),
        QStringLiteral("co_yield"),
        QStringLiteral("compl"),
        QStringLiteral("concept"),
        QStringLiteral("const"),
        QStringLiteral("consteval"),
        QStringLiteral("constexpr"),
        QStringLiteral("constinit"),
        QStringLiteral("const_cast"),
        QStringLiteral("continue"),
        QStringLiteral("decltype"),
        QStringLiteral("default"),
        QStringLiteral("delete"),
        QStringLiteral("do"),
        QStringLiteral("dynamic_cast"),
        QStringLiteral("else"),
        QStringLiteral("enum"),
        QStringLiteral("explicit"),
        QStringLiteral("export"),
        QStringLiteral("extern"),
        QStringLiteral("final"),
        QStringLiteral("for"),
        QStringLiteral("friend"),
        QStringLiteral("goto"),
        QStringLiteral("if"),
        QStringLiteral("import"),
        QStringLiteral("inline"),
        QStringLiteral("module"),
        QStringLiteral("mutable"),
        QStringLiteral("namespace"),
        QStringLiteral("new"),
        QStringLiteral("noexcept"),
        QStringLiteral("not"),
        QStringLiteral("not_eq"),
        QStringLiteral("operator"),
        QStringLiteral("or"),
        QStringLiteral("or_eq"),
        QStringLiteral("override"),
        QStringLiteral("private"),
        QStringLiteral("protected"),
        QStringLiteral("public"),
        QStringLiteral("register"),
        QStringLiteral("reinterpret_cast"),
        QStringLiteral("requires"),
        QStringLiteral("return"),
        QStringLiteral("sizeof"),
        QStringLiteral("static"),
        QStringLiteral("static_assert"),
        QStringLiteral("static_cast"),
        QStringLiteral("struct"),
        QStringLiteral("switch"),
        QStringLiteral("template"),
        QStringLiteral("this"),
        QStringLiteral("thread_local"),
        QStringLiteral("throw"),
        QStringLiteral("try"),
        QStringLiteral("typedef"),
        QStringLiteral("typename"),
        QStringLiteral("union"),
        QStringLiteral("using"),
        QStringLiteral("virtual"),
        QStringLiteral("volatile"),
        QStringLiteral("while"),
        QStringLiteral("xor"),
        QStringLiteral("xor_eq"),
    };
    return values;
}

const QSet<QString>& types()
{
    static const QSet<QString> values {
        QStringLiteral("bool"),     QStringLiteral("char"),    QStringLiteral("char8_t"),  QStringLiteral("char16_t"),
        QStringLiteral("char32_t"), QStringLiteral("double"),  QStringLiteral("float"),    QStringLiteral("int"),
        QStringLiteral("long"),     QStringLiteral("short"),   QStringLiteral("signed"),   QStringLiteral("unsigned"),
        QStringLiteral("void"),     QStringLiteral("wchar_t"), QStringLiteral("size_t"),   QStringLiteral("ptrdiff_t"),
        QStringLiteral("ssize_t"),  QStringLiteral("int8_t"),  QStringLiteral("int16_t"),  QStringLiteral("int32_t"),
        QStringLiteral("int64_t"),  QStringLiteral("uint8_t"), QStringLiteral("uint16_t"), QStringLiteral("uint32_t"),
        QStringLiteral("uint64_t"),
    };
    return values;
}

const QSet<QString>& namespaces()
{
    static const QSet<QString> values {
        QStringLiteral("std"),
    };
    return values;
}

const QSet<QString>& builtins()
{
    static const QSet<QString> values {
        QStringLiteral("false"),
        QStringLiteral("true"),
        QStringLiteral("nullptr"),
        QStringLiteral("NULL"),
    };
    return values;
}

bool isIdentifierStart(QChar character)
{
    return character.isLetter() || character == QLatin1Char { '_' };
}

bool isIdentifierPart(QChar character)
{
    return character.isLetterOrNumber() || character == QLatin1Char { '_' };
}

bool isMacroLike(const QString& token)
{
    bool hasUpper = false;
    for (const QChar character : token)
    {
        if (character >= QLatin1Char { 'A' } && character <= QLatin1Char { 'Z' })
        {
            hasUpper = true;
        }
        else if (!character.isDigit() && character != QLatin1Char { '_' })
        {
            // Lowercase letters and non-ASCII identifiers are not macros.
            return false;
        }
    }
    return hasUpper;
}

int stringEnd(const QString& text, int quotePosition, QChar quote)
{
    int index = quotePosition + 1;
    while (index < text.size())
    {
        if (text.at(index) == QLatin1Char { '\\' })
        {
            index += 2;
            continue;
        }
        if (text.at(index) == quote)
        {
            return index + 1;
        }
        ++index;
    }
    return text.size();
}

int numberEnd(const QString& text, int start)
{
    int index = start;
    if (text.at(index) == QLatin1Char { '.' })
    {
        ++index;
    }

    while (index < text.size())
    {
        const QChar character = text.at(index);
        if (character.isLetterOrNumber() || character == QLatin1Char { '.' } || character == QLatin1Char { '_' } ||
            character == QLatin1Char { '\'' })
        {
            ++index;
            continue;
        }
        if ((character == QLatin1Char { '+' } || character == QLatin1Char { '-' }) && index > start)
        {
            const QChar previous = text.at(index - 1);
            if (previous == QLatin1Char { 'e' } || previous == QLatin1Char { 'E' } || previous == QLatin1Char { 'p' } ||
                previous == QLatin1Char { 'P' })
            {
                ++index;
                continue;
            }
        }
        break;
    }
    return index;
}

int rawStringEnd(const QString& text, int tokenStart, int tokenEnd)
{
    const int prefixEnd = tokenEnd;
    if (prefixEnd >= text.size() || text.at(prefixEnd) != QLatin1Char { '"' })
    {
        return -1;
    }

    const int delimiterStart = prefixEnd + 1;
    const int paren = text.indexOf(QLatin1Char { '(' }, delimiterStart);
    if (paren < 0 || paren - delimiterStart > RawDelimiterLimit)
    {
        return -1;
    }

    const QString delimiter = text.mid(delimiterStart, paren - delimiterStart);
    const QString terminator = QStringLiteral(")") + delimiter + QStringLiteral("\"");
    const int close = text.indexOf(terminator, paren + 1);
    return close < 0 ? text.size() : close + terminator.size();
}
} // namespace

bool suCppIsKeyword(const QString& token)
{
    return keywords().contains(token);
}

SuCppHighlighter::SuCppHighlighter(QTextDocument* document) :
    SuHighlighter { document }
{
}

void SuCppHighlighter::highlightBlock(const QString& text)
{
    const bool formatRoles = formatsBlock(currentBlock().blockNumber());
    setCurrentBlockState(scanBlock(text, previousBlockState(), formatRoles));
    SuHighlighter::highlightBlock(text);
}

int SuCppHighlighter::scanBlock(const QString& text, int initialState, bool formatRoles)
{
    int index = 0;
    bool firstNonSpace = true;

    if (initialState == BlockCommentState)
    {
        const int close = text.indexOf(QStringLiteral("*/"));
        if (close < 0)
        {
            if (formatRoles)
            {
                setRoleFormat(0, text.size(), SuHighlightRole::Comment);
            }
            return BlockCommentState;
        }

        if (formatRoles)
        {
            setRoleFormat(0, close + 2, SuHighlightRole::Comment);
        }
        index = close + 2;
        firstNonSpace = false;
    }

    while (index < text.size())
    {
        const QChar character = text.at(index);

        if (character.isSpace())
        {
            ++index;
            continue;
        }

        if (character == QLatin1Char { '/' } && index + 1 < text.size() && text.at(index + 1) == QLatin1Char { '/' })
        {
            if (formatRoles)
            {
                setRoleFormat(index, text.size() - index, SuHighlightRole::Comment);
            }
            return 0;
        }

        if (character == QLatin1Char { '/' } && index + 1 < text.size() && text.at(index + 1) == QLatin1Char { '*' })
        {
            const int close = text.indexOf(QStringLiteral("*/"), index + 2);
            if (close < 0)
            {
                if (formatRoles)
                {
                    setRoleFormat(index, text.size() - index, SuHighlightRole::Comment);
                }
                return BlockCommentState;
            }

            if (formatRoles)
            {
                setRoleFormat(index, close + 2 - index, SuHighlightRole::Comment);
            }
            index = close + 2;
            firstNonSpace = false;
            continue;
        }

        if (character == QLatin1Char { '"' } || character == QLatin1Char { '\'' })
        {
            const int end = stringEnd(text, index, character);
            if (formatRoles)
            {
                setRoleFormat(index, end - index, SuHighlightRole::String);
            }
            index = end;
            firstNonSpace = false;
            continue;
        }

        if (firstNonSpace && character == QLatin1Char { '#' })
        {
            if (formatRoles)
            {
                setRoleFormat(index, text.size() - index, SuHighlightRole::Preprocessor);

                // The directive keeps the preprocessor color; an include path is a string, the
                // same role the tree-sitter query gives quoted and angle-bracket headers.
                int cursor = index + 1;
                while (cursor < text.size() && text.at(cursor).isSpace())
                {
                    ++cursor;
                }
                const int directiveStart = cursor;
                while (cursor < text.size() && (text.at(cursor).isLetter() || text.at(cursor) == QLatin1Char { '_' }))
                {
                    ++cursor;
                }
                const QString directive = text.mid(directiveStart, cursor - directiveStart);
                if (directive == QStringLiteral("include") || directive == QStringLiteral("include_next") ||
                    directive == QStringLiteral("import"))
                {
                    while (cursor < text.size() && text.at(cursor).isSpace())
                    {
                        ++cursor;
                    }
                    if (cursor < text.size() &&
                        (text.at(cursor) == QLatin1Char { '"' } || text.at(cursor) == QLatin1Char { '<' }))
                    {
                        const QChar closing =
                            text.at(cursor) == QLatin1Char { '"' } ? QLatin1Char { '"' } : QLatin1Char { '>' };
                        const int end = text.indexOf(closing, cursor + 1);
                        if (end >= 0)
                        {
                            setRoleFormat(cursor, end + 1 - cursor, SuHighlightRole::String);
                        }
                    }
                }
            }
            return 0;
        }

        if (character.isDigit() ||
            (character == QLatin1Char { '.' } && index + 1 < text.size() && text.at(index + 1).isDigit()))
        {
            const int end = numberEnd(text, index);
            if (formatRoles)
            {
                setRoleFormat(index, end - index, SuHighlightRole::Number);
            }
            index = end;
            firstNonSpace = false;
            continue;
        }

        if (isIdentifierStart(character))
        {
            int end = index + 1;
            while (end < text.size() && isIdentifierPart(text.at(end)))
            {
                ++end;
            }

            const int rawEnd = rawStringEnd(text, index, end);
            if (rawEnd >= 0)
            {
                if (formatRoles)
                {
                    setRoleFormat(index, rawEnd - index, SuHighlightRole::String);
                }
                index = rawEnd;
                firstNonSpace = false;
                continue;
            }

            if (formatRoles)
            {
                const QString token = text.mid(index, end - index);
                setRoleFormat(index, end - index, classify(token, text, end));
            }
            index = end;
            firstNonSpace = false;
            continue;
        }

        firstNonSpace = false;
        ++index;
    }

    return 0;
}

SuHighlightRole SuCppHighlighter::classify(const QString& token, const QString& text, int tokenEnd)
{
    if (suCppIsKeyword(token))
    {
        return SuHighlightRole::Keyword;
    }
    if (namespaces().contains(token))
    {
        return SuHighlightRole::Namespace;
    }
    if (types().contains(token))
    {
        return SuHighlightRole::Type;
    }
    if (builtins().contains(token))
    {
        return SuHighlightRole::Builtin;
    }
    if (isMacroLike(token))
    {
        return SuHighlightRole::Macro;
    }

    int next = tokenEnd;
    while (next < text.size() && text.at(next).isSpace())
    {
        ++next;
    }
    if (next < text.size() && text.at(next) == QLatin1Char { '(' })
    {
        return SuHighlightRole::Function;
    }

    return SuHighlightRole::Normal;
}

QT_END_NAMESPACE
