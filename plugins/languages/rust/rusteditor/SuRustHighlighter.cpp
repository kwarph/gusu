// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuRustHighlighter.h"

#include <QSet>
#include <QString>

QT_BEGIN_NAMESPACE

namespace
{
constexpr int BlockCommentStateBase = 1;
constexpr int BlockCommentStateMax = 512;
constexpr int StringState = 1000;
constexpr int RawStringStateBase = 1001;
constexpr int RawStringHashLimit = 255;

const QSet<QString>& keywords()
{
    static const QSet<QString> values {
        QStringLiteral("as"),          QStringLiteral("async"),    QStringLiteral("await"),  QStringLiteral("break"),
        QStringLiteral("const"),       QStringLiteral("continue"), QStringLiteral("crate"),  QStringLiteral("default"),
        QStringLiteral("dyn"),         QStringLiteral("else"),     QStringLiteral("enum"),   QStringLiteral("extern"),
        QStringLiteral("fn"),          QStringLiteral("for"),      QStringLiteral("gen"),    QStringLiteral("if"),
        QStringLiteral("impl"),        QStringLiteral("in"),       QStringLiteral("let"),    QStringLiteral("loop"),
        QStringLiteral("macro_rules"), QStringLiteral("match"),    QStringLiteral("mod"),    QStringLiteral("move"),
        QStringLiteral("mut"),         QStringLiteral("pub"),      QStringLiteral("raw"),    QStringLiteral("ref"),
        QStringLiteral("return"),      QStringLiteral("static"),   QStringLiteral("struct"), QStringLiteral("super"),
        QStringLiteral("trait"),       QStringLiteral("type"),     QStringLiteral("union"),  QStringLiteral("unsafe"),
        QStringLiteral("use"),         QStringLiteral("where"),    QStringLiteral("while"),  QStringLiteral("yield"),
    };
    return values;
}

const QSet<QString>& primitiveTypes()
{
    static const QSet<QString> values {
        QStringLiteral("bool"),  QStringLiteral("char"), QStringLiteral("str"),   QStringLiteral("u8"),
        QStringLiteral("u16"),   QStringLiteral("u32"),  QStringLiteral("u64"),   QStringLiteral("u128"),
        QStringLiteral("usize"), QStringLiteral("i8"),   QStringLiteral("i16"),   QStringLiteral("i32"),
        QStringLiteral("i64"),   QStringLiteral("i128"), QStringLiteral("isize"), QStringLiteral("f32"),
        QStringLiteral("f64"),
    };
    return values;
}

const QSet<QString>& builtinValues()
{
    static const QSet<QString> values {
        QStringLiteral("false"),
        QStringLiteral("self"),
        QStringLiteral("true"),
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

int identifierEnd(const QString& text, int start)
{
    int index = start + 1;
    while (index < text.size() && isIdentifierPart(text.at(index)))
    {
        ++index;
    }
    return index;
}

bool isRawStringPrefix(const QString& token)
{
    return token == QLatin1String { "r" } || token == QLatin1String { "br" } || token == QLatin1String { "cr" };
}

/// Parses the hash/quote delimiter of a raw string after its prefix token.
bool rawDelimiterAt(const QString& text, int position, int* hashCount, int* quotePosition)
{
    int cursor = position;
    int hashes = 0;
    while (cursor < text.size() && text.at(cursor) == QLatin1Char { '#' })
    {
        ++hashes;
        ++cursor;
    }
    if (cursor >= text.size() || text.at(cursor) != QLatin1Char { '"' })
    {
        return false;
    }
    *hashCount = hashes;
    *quotePosition = cursor;
    return true;
}

/// Returns the index after the closing quote, or -1 when the string continues on the next block.
int regularStringEnd(const QString& text, int contentStart)
{
    int cursor = contentStart;
    while (cursor < text.size())
    {
        const QChar character = text.at(cursor);
        if (character == QLatin1Char { '\\' })
        {
            cursor += 2;
            continue;
        }
        if (character == QLatin1Char { '"' })
        {
            return cursor + 1;
        }
        ++cursor;
    }
    return -1;
}

int rawStringEnd(const QString& text, int contentStart, int hashCount)
{
    const QString terminator = QStringLiteral("\"") + QString(qMax(0, hashCount), QLatin1Char { '#' });
    const int close = text.indexOf(terminator, contentStart);
    return close < 0 ? -1 : close + terminator.size();
}

/**
 * Scans a block comment with @p depth nesting already open. Returns the index after the closing
 * marker, or the end of the line when the comment is still open; @p depth is left at the
 * remaining nesting.
 */
int blockCommentEnd(const QString& text, int contentStart, int* depth)
{
    int cursor = contentStart;
    int current = *depth;
    while (cursor < text.size() && current > 0)
    {
        const int open = text.indexOf(QStringLiteral("/*"), cursor);
        const int close = text.indexOf(QStringLiteral("*/"), cursor);
        if (close < 0)
        {
            cursor = text.size();
            break;
        }
        if (open >= 0 && open < close)
        {
            ++current;
            cursor = open + 2;
        }
        else
        {
            --current;
            cursor = close + 2;
        }
    }
    *depth = current;
    return cursor;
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
        if (character.isLetterOrNumber() || character == QLatin1Char { '_' })
        {
            ++index;
            continue;
        }
        if (character == QLatin1Char { '.' } && index + 1 < text.size() && text.at(index + 1).isDigit() &&
            (index == start || text.at(index - 1) != QLatin1Char { '.' }))
        {
            ++index;
            continue;
        }
        if ((character == QLatin1Char { '+' } || character == QLatin1Char { '-' }) && index > start &&
            (text.at(index - 1) == QLatin1Char { 'e' } || text.at(index - 1) == QLatin1Char { 'E' }))
        {
            ++index;
            continue;
        }
        break;
    }
    return index;
}

/// Distinguishes a character literal from a lifetime (`'a`) or a label.
int characterEnd(const QString& text, int quote, SuHighlightRole* role)
{
    int cursor = quote + 1;
    if (cursor >= text.size())
    {
        return quote + 1;
    }

    if (text.at(cursor) == QLatin1Char { '\\' })
    {
        cursor += 2;
        while (cursor < text.size() && text.at(cursor) != QLatin1Char { '\'' } &&
               text.at(cursor) != QLatin1Char { '\n' })
        {
            ++cursor;
        }
        if (cursor < text.size() && text.at(cursor) == QLatin1Char { '\'' })
        {
            *role = SuHighlightRole::String;
            return cursor + 1;
        }
        *role = SuHighlightRole::String;
        return cursor;
    }

    if (isIdentifierStart(text.at(cursor)))
    {
        const int end = identifierEnd(text, cursor);
        if (end < text.size() && text.at(end) == QLatin1Char { '\'' })
        {
            *role = SuHighlightRole::String;
            return end + 1;
        }
        *role = SuHighlightRole::Type;
        return end;
    }

    int end = cursor + 1;
    if (end < text.size() && text.at(cursor).isHighSurrogate() && text.at(end).isLowSurrogate())
    {
        ++end;
    }
    if (end < text.size() && text.at(end) == QLatin1Char { '\'' })
    {
        *role = SuHighlightRole::String;
        return end + 1;
    }
    return quote + 1;
}
} // namespace

SuRustHighlighter::SuRustHighlighter(QTextDocument* document) :
    SuHighlighter { document }
{
}

void SuRustHighlighter::highlightBlock(const QString& text)
{
    const bool formatRoles = formatsBlock(currentBlock().blockNumber());
    setCurrentBlockState(scanBlock(text, previousBlockState(), formatRoles));
    SuHighlighter::highlightBlock(text);
}

int SuRustHighlighter::scanBlock(const QString& text, int initialState, bool formatRoles)
{
    int state = qMax(0, initialState);
    int index = 0;
    bool expectFunctionName = false;
    bool expectMacroName = false;
    bool afterDot = false;

    if (state >= BlockCommentStateBase && state <= BlockCommentStateMax)
    {
        int depth = state;
        const int end = blockCommentEnd(text, 0, &depth);
        if (formatRoles)
        {
            setRoleFormat(0, end, SuHighlightRole::Comment);
        }
        if (depth > 0)
        {
            return qMin(depth, BlockCommentStateMax);
        }
        index = end;
        state = 0;
    }
    else if (state == StringState)
    {
        const int end = regularStringEnd(text, 0);
        if (end < 0)
        {
            if (formatRoles)
            {
                setRoleFormat(0, text.size(), SuHighlightRole::String);
            }
            return StringState;
        }
        if (formatRoles)
        {
            setRoleFormat(0, end, SuHighlightRole::String);
        }
        index = end;
        state = 0;
    }
    else if (state >= RawStringStateBase)
    {
        const int hashes = state - RawStringStateBase;
        const int end = rawStringEnd(text, 0, hashes);
        if (end < 0)
        {
            if (formatRoles)
            {
                setRoleFormat(0, text.size(), SuHighlightRole::String);
            }
            return RawStringStateBase + qMin(hashes, RawStringHashLimit);
        }
        if (formatRoles)
        {
            setRoleFormat(0, end, SuHighlightRole::String);
        }
        index = end;
        state = 0;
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
            int depth = 1;
            const int end = blockCommentEnd(text, index + 2, &depth);
            if (formatRoles)
            {
                setRoleFormat(index, end - index, SuHighlightRole::Comment);
            }
            if (depth > 0)
            {
                return qMin(depth, BlockCommentStateMax);
            }
            index = end;
            continue;
        }

        if (character == QLatin1Char { '"' })
        {
            const int end = regularStringEnd(text, index + 1);
            if (end < 0)
            {
                if (formatRoles)
                {
                    setRoleFormat(index, text.size() - index, SuHighlightRole::String);
                }
                return StringState;
            }
            if (formatRoles)
            {
                setRoleFormat(index, end - index, SuHighlightRole::String);
            }
            index = end;
            continue;
        }

        if (character == QLatin1Char { '\'' })
        {
            SuHighlightRole role = SuHighlightRole::Normal;
            const int end = characterEnd(text, index, &role);
            if (end <= index + 1)
            {
                ++index;
                continue;
            }
            if (formatRoles)
            {
                setRoleFormat(index, end - index, role);
            }
            index = end;
            continue;
        }

        if (character == QLatin1Char { '#' })
        {
            int cursor = index + 1;
            if (cursor < text.size() && text.at(cursor) == QLatin1Char { '!' })
            {
                ++cursor;
            }
            if (cursor < text.size() && text.at(cursor) == QLatin1Char { '[' })
            {
                int depth = 0;
                while (cursor < text.size())
                {
                    const QChar bracket = text.at(cursor);
                    if (bracket == QLatin1Char { '[' })
                    {
                        ++depth;
                    }
                    else if (bracket == QLatin1Char { ']' })
                    {
                        --depth;
                        if (depth == 0)
                        {
                            ++cursor;
                            break;
                        }
                    }
                    ++cursor;
                }
                if (formatRoles)
                {
                    setRoleFormat(index, cursor - index, SuHighlightRole::Preprocessor);
                }
                index = cursor;
                afterDot = false;
                continue;
            }
            afterDot = false;
            ++index;
            continue;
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
            afterDot = false;
            continue;
        }

        if (isIdentifierStart(character))
        {
            const int end = identifierEnd(text, index);
            const QString token = text.mid(index, end - index);

            if (isRawStringPrefix(token))
            {
                int hashes = 0;
                int quote = -1;
                if (rawDelimiterAt(text, end, &hashes, &quote))
                {
                    const int stringEnd = rawStringEnd(text, quote + 1, hashes);
                    if (stringEnd < 0)
                    {
                        if (formatRoles)
                        {
                            setRoleFormat(index, text.size() - index, SuHighlightRole::String);
                        }
                        return RawStringStateBase + qMin(hashes, RawStringHashLimit);
                    }
                    if (formatRoles)
                    {
                        setRoleFormat(index, stringEnd - index, SuHighlightRole::String);
                    }
                    index = stringEnd;
                    afterDot = false;
                    expectFunctionName = false;
                    expectMacroName = false;
                    continue;
                }
                if (token == QLatin1String { "r" } && end < text.size() && text.at(end) == QLatin1Char { '#' } &&
                    end + 1 < text.size() && isIdentifierStart(text.at(end + 1)))
                {
                    // Raw identifier (r#match, r#type, ...): consume the prefix and classify the
                    // identifier it guards.
                    const int rawEnd = identifierEnd(text, end + 1);
                    const QString rawToken = text.mid(end + 1, rawEnd - end - 1);
                    if (formatRoles)
                    {
                        setRoleFormat(index, rawEnd - index,
                                      classify(rawToken, text, rawEnd, expectFunctionName, expectMacroName, afterDot));
                    }
                    expectFunctionName = false;
                    expectMacroName = false;
                    afterDot = false;
                    index = rawEnd;
                    continue;
                }
            }

            if ((token == QLatin1String { "b" } || token == QLatin1String { "c" }) && end < text.size() &&
                text.at(end) == QLatin1Char { '"' })
            {
                const int stringEnd = regularStringEnd(text, end + 1);
                if (stringEnd < 0)
                {
                    if (formatRoles)
                    {
                        setRoleFormat(index, text.size() - index, SuHighlightRole::String);
                    }
                    return StringState;
                }
                if (formatRoles)
                {
                    setRoleFormat(index, stringEnd - index, SuHighlightRole::String);
                }
                index = stringEnd;
                afterDot = false;
                expectFunctionName = false;
                expectMacroName = false;
                continue;
            }

            if (token == QLatin1String { "b" } && end < text.size() && text.at(end) == QLatin1Char { '\'' })
            {
                SuHighlightRole role = SuHighlightRole::String;
                const int stringEnd = characterEnd(text, end, &role);
                if (formatRoles)
                {
                    setRoleFormat(index, stringEnd - index, SuHighlightRole::String);
                }
                index = stringEnd;
                afterDot = false;
                expectFunctionName = false;
                expectMacroName = false;
                continue;
            }

            if (formatRoles)
            {
                setRoleFormat(index, end - index,
                              classify(token, text, end, expectFunctionName, expectMacroName, afterDot));
            }

            const bool functionKeyword = token == QLatin1String { "fn" };
            const bool macroRulesKeyword = token == QLatin1String { "macro_rules" };
            if (functionKeyword)
            {
                expectFunctionName = true;
            }
            else
            {
                expectFunctionName = false;
            }
            if (macroRulesKeyword)
            {
                int next = end;
                while (next < text.size() && text.at(next).isSpace())
                {
                    ++next;
                }
                expectMacroName = next < text.size() && text.at(next) == QLatin1Char { '!' };
            }
            else
            {
                expectMacroName = false;
            }
            afterDot = false;
            index = end;
            continue;
        }

        afterDot = character == QLatin1Char { '.' };
        ++index;
    }

    return 0;
}

SuHighlightRole SuRustHighlighter::classify(
    const QString& token, const QString& text, int tokenEnd, bool functionName, bool macroName, bool afterDot)
{
    if (keywords().contains(token))
    {
        return SuHighlightRole::Keyword;
    }
    if (primitiveTypes().contains(token))
    {
        return SuHighlightRole::Builtin;
    }
    if (builtinValues().contains(token))
    {
        return SuHighlightRole::Builtin;
    }
    if (token == QLatin1String { "Self" })
    {
        return SuHighlightRole::Type;
    }
    if (functionName)
    {
        return SuHighlightRole::Function;
    }
    if (macroName)
    {
        return SuHighlightRole::Macro;
    }

    int next = tokenEnd;
    while (next < text.size() && text.at(next).isSpace())
    {
        ++next;
    }
    const QChar nextCharacter = next < text.size() ? text.at(next) : QChar {};
    const bool macroInvocation =
        nextCharacter == QLatin1Char { '!' } && (next + 1 >= text.size() || text.at(next + 1) != QLatin1Char { '=' });

    if (macroInvocation)
    {
        return SuHighlightRole::Macro;
    }
    if (!token.isEmpty() && token.front().isUpper())
    {
        // Constants (SCREAMING_SNAKE), enum variants and constructors.
        return SuHighlightRole::Builtin;
    }
    if (nextCharacter == QLatin1Char { '(' })
    {
        return SuHighlightRole::Function;
    }
    if (afterDot)
    {
        return SuHighlightRole::Field;
    }
    return SuHighlightRole::Normal;
}

QT_END_NAMESPACE
