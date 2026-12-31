// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuPythonHighlighter.h"

#include <QSet>
#include <QString>

QT_BEGIN_NAMESPACE

namespace
{
constexpr int TripleSingleState = 1;
constexpr int TripleDoubleState = 2;
constexpr int SingleStringState = 3;
constexpr int DoubleStringState = 4;

const QSet<QString>& keywords()
{
    static const QSet<QString> values {
        QStringLiteral("as"),     QStringLiteral("assert"),   QStringLiteral("async"),  QStringLiteral("await"),
        QStringLiteral("break"),  QStringLiteral("case"),     QStringLiteral("class"),  QStringLiteral("continue"),
        QStringLiteral("def"),    QStringLiteral("del"),      QStringLiteral("elif"),   QStringLiteral("else"),
        QStringLiteral("except"), QStringLiteral("finally"),  QStringLiteral("for"),    QStringLiteral("from"),
        QStringLiteral("global"), QStringLiteral("if"),       QStringLiteral("import"), QStringLiteral("lambda"),
        QStringLiteral("match"),  QStringLiteral("nonlocal"), QStringLiteral("pass"),   QStringLiteral("raise"),
        QStringLiteral("return"), QStringLiteral("try"),      QStringLiteral("while"),  QStringLiteral("with"),
        QStringLiteral("yield"),
    };
    return values;
}

const QSet<QString>& builtins()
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
        QStringLiteral("None"),         QStringLiteral("True"),       QStringLiteral("False"),
        QStringLiteral("cls"),          QStringLiteral("self"),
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

bool isStringPrefix(const QString& token)
{
    const QString lower = token.toLower();
    return lower == QLatin1String { "r" } || lower == QLatin1String { "u" } || lower == QLatin1String { "b" } ||
           lower == QLatin1String { "f" } || lower == QLatin1String { "br" } || lower == QLatin1String { "rb" } ||
           lower == QLatin1String { "fr" } || lower == QLatin1String { "rf" };
}

int stringEnd(const QString& text, int contentStart, QChar quote)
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
        if (character == quote)
        {
            return cursor + 1;
        }
        ++cursor;
    }
    return -1;
}

int tripleStringEnd(const QString& text, int contentStart, QChar quote)
{
    const QString terminator = QString(3, quote);
    const int close = text.indexOf(terminator, contentStart);
    return close < 0 ? -1 : close + 3;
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

SuPythonHighlighter::SuPythonHighlighter(QTextDocument* document) :
    SuHighlighter { document }
{
}

void SuPythonHighlighter::highlightBlock(const QString& text)
{
    const bool formatRoles = formatsBlock(currentBlock().blockNumber());
    setCurrentBlockState(scanBlock(text, previousBlockState(), formatRoles));
    SuHighlighter::highlightBlock(text);
}

int SuPythonHighlighter::scanBlock(const QString& text, int initialState, bool formatRoles)
{
    int state = qMax(0, initialState);
    int index = 0;
    bool expectFunctionName = false;
    bool expectClassName = false;
    bool expectDecoratorName = false;
    bool afterDot = false;
    bool lineStart = true;

    if (state == TripleSingleState || state == TripleDoubleState)
    {
        const QChar quote = state == TripleSingleState ? QLatin1Char { '\'' } : QLatin1Char { '"' };
        const int end = tripleStringEnd(text, 0, quote);
        if (end < 0)
        {
            if (formatRoles)
            {
                setRoleFormat(0, text.size(), SuHighlightRole::String);
            }
            return state;
        }
        if (formatRoles)
        {
            setRoleFormat(0, end, SuHighlightRole::String);
        }
        index = end;
        state = 0;
    }
    else if (state == SingleStringState || state == DoubleStringState)
    {
        const QChar quote = state == SingleStringState ? QLatin1Char { '\'' } : QLatin1Char { '"' };
        const int end = stringEnd(text, 0, quote);
        if (end < 0)
        {
            if (formatRoles)
            {
                setRoleFormat(0, text.size(), SuHighlightRole::String);
            }
            return state;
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

        if (character == QLatin1Char { '#' })
        {
            if (formatRoles)
            {
                setRoleFormat(index, text.size() - index, SuHighlightRole::Comment);
            }
            return 0;
        }

        if (character == QLatin1Char { '\'' } || character == QLatin1Char { '"' })
        {
            const bool triple =
                index + 2 < text.size() && text.at(index + 1) == character && text.at(index + 2) == character;
            if (triple)
            {
                const int end = tripleStringEnd(text, index + 3, character);
                if (end < 0)
                {
                    if (formatRoles)
                    {
                        setRoleFormat(index, text.size() - index, SuHighlightRole::String);
                    }
                    return character == QLatin1Char { '\'' } ? TripleSingleState : TripleDoubleState;
                }
                if (formatRoles)
                {
                    setRoleFormat(index, end - index, SuHighlightRole::String);
                }
                index = end;
            }
            else
            {
                const int end = stringEnd(text, index + 1, character);
                if (end < 0)
                {
                    if (formatRoles)
                    {
                        setRoleFormat(index, text.size() - index, SuHighlightRole::String);
                    }
                    return character == QLatin1Char { '\'' } ? SingleStringState : DoubleStringState;
                }
                if (formatRoles)
                {
                    setRoleFormat(index, end - index, SuHighlightRole::String);
                }
                index = end;
            }
            lineStart = false;
            afterDot = false;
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
            lineStart = false;
            afterDot = false;
            continue;
        }

        if (isIdentifierStart(character))
        {
            const int end = identifierEnd(text, index);
            const QString token = text.mid(index, end - index);

            if (isStringPrefix(token) && end < text.size() &&
                (text.at(end) == QLatin1Char { '\'' } || text.at(end) == QLatin1Char { '"' }))
            {
                const QChar quote = text.at(end);
                const bool triple = end + 2 < text.size() && text.at(end + 1) == quote && text.at(end + 2) == quote;
                if (triple)
                {
                    const int stringEndPos = tripleStringEnd(text, end + 3, quote);
                    if (stringEndPos < 0)
                    {
                        if (formatRoles)
                        {
                            setRoleFormat(index, text.size() - index, SuHighlightRole::String);
                        }
                        return quote == QLatin1Char { '\'' } ? TripleSingleState : TripleDoubleState;
                    }
                    if (formatRoles)
                    {
                        setRoleFormat(index, stringEndPos - index, SuHighlightRole::String);
                    }
                    index = stringEndPos;
                }
                else
                {
                    const int stringEndPos = stringEnd(text, end + 1, quote);
                    if (stringEndPos < 0)
                    {
                        if (formatRoles)
                        {
                            setRoleFormat(index, text.size() - index, SuHighlightRole::String);
                        }
                        return quote == QLatin1Char { '\'' } ? SingleStringState : DoubleStringState;
                    }
                    if (formatRoles)
                    {
                        setRoleFormat(index, stringEndPos - index, SuHighlightRole::String);
                    }
                    index = stringEndPos;
                }
                lineStart = false;
                afterDot = false;
                continue;
            }

            if (formatRoles)
            {
                setRoleFormat(
                    index, end - index,
                    classify(token, text, end, expectFunctionName, expectClassName, expectDecoratorName, afterDot));
            }

            if (token == QLatin1String { "def" })
            {
                expectFunctionName = true;
            }
            else if (token == QLatin1String { "class" })
            {
                expectClassName = true;
            }
            else
            {
                expectFunctionName = false;
                expectClassName = false;
            }
            expectDecoratorName = false;
            afterDot = false;
            lineStart = false;
            index = end;
            continue;
        }

        if (character == QLatin1Char { '@' } && lineStart)
        {
            expectDecoratorName = true;
            afterDot = false;
            lineStart = false;
            ++index;
            continue;
        }

        afterDot = character == QLatin1Char { '.' };
        lineStart = false;
        ++index;
    }

    return 0;
}

SuHighlightRole SuPythonHighlighter::classify(const QString& token,
                                              const QString& text,
                                              int tokenEnd,
                                              bool functionName,
                                              bool className,
                                              bool decoratorName,
                                              bool afterDot)
{
    if (keywords().contains(token))
    {
        return SuHighlightRole::Keyword;
    }
    if (builtins().contains(token))
    {
        return SuHighlightRole::Builtin;
    }
    if (functionName)
    {
        return SuHighlightRole::Function;
    }
    if (className)
    {
        return SuHighlightRole::Type;
    }
    if (decoratorName)
    {
        return SuHighlightRole::Function;
    }
    if (isScreamingSnake(token))
    {
        return SuHighlightRole::Builtin;
    }
    if (!token.isEmpty() && token.front().isUpper())
    {
        return SuHighlightRole::Type;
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
    if (afterDot)
    {
        return SuHighlightRole::Field;
    }
    return SuHighlightRole::Normal;
}

QT_END_NAMESPACE
