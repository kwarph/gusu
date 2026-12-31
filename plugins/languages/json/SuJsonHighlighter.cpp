// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuJsonHighlighter.h"

#include <QTextDocument>

QT_BEGIN_NAMESPACE

namespace
{
bool isFollowedByColon(const QString& text, int position)
{
    int index = position;
    while (index < text.size() && text.at(index).isSpace())
    {
        ++index;
    }
    return index < text.size() && text.at(index) == QLatin1Char { ':' };
}

int stringEnd(const QString& text, int quotePosition)
{
    int index = quotePosition + 1;
    while (index < text.size())
    {
        if (text.at(index) == QLatin1Char { '\\' })
        {
            index += 2;
            continue;
        }
        if (text.at(index) == QLatin1Char { '"' })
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
    if (index < text.size() && text.at(index) == QLatin1Char { '-' })
    {
        ++index;
    }
    while (index < text.size() && text.at(index).isDigit())
    {
        ++index;
    }
    if (index < text.size() && text.at(index) == QLatin1Char { '.' })
    {
        ++index;
        while (index < text.size() && text.at(index).isDigit())
        {
            ++index;
        }
    }
    if (index < text.size() && (text.at(index) == QLatin1Char { 'e' } || text.at(index) == QLatin1Char { 'E' }))
    {
        const int exponentStart = index;
        ++index;
        if (index < text.size() && (text.at(index) == QLatin1Char { '+' } || text.at(index) == QLatin1Char { '-' }))
        {
            ++index;
        }
        const int digitsStart = index;
        while (index < text.size() && text.at(index).isDigit())
        {
            ++index;
        }
        if (digitsStart == index)
        {
            index = exponentStart;
        }
    }
    return index;
}
} // namespace

SuJsonHighlighter::SuJsonHighlighter(QTextDocument* document) :
    SuHighlighter { document }
{
}

void SuJsonHighlighter::highlightBlock(const QString& text)
{
    const bool formatRoles = formatsBlock(currentBlock().blockNumber());
    // The fallback is stateless: strict JSON has no multi-line constructs and a large JSONC
    // block comment is left to the tree-sitter engine. Leaving the block state untouched (the
    // default -1) is important: assigning 0 would look like a state change to QSyntaxHighlighter
    // and make every rehighlightBlock() walk the rest of the document.
    scanBlock(text, formatRoles);
    SuHighlighter::highlightBlock(text);
}

void SuJsonHighlighter::scanBlock(const QString& text, bool formatRoles)
{
    int index = 0;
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
            return;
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
                return;
            }
            if (formatRoles)
            {
                setRoleFormat(index, close + 2 - index, SuHighlightRole::Comment);
            }
            index = close + 2;
            continue;
        }

        if (character == QLatin1Char { '"' })
        {
            const int end = stringEnd(text, index);
            if (formatRoles)
            {
                const SuHighlightRole role =
                    isFollowedByColon(text, end) ? SuHighlightRole::Field : SuHighlightRole::String;
                setRoleFormat(index, end - index, role);
            }
            index = end;
            continue;
        }

        if (character == QLatin1Char { '-' } && index + 1 < text.size() && text.at(index + 1).isDigit())
        {
            if (formatRoles)
            {
                const int end = numberEnd(text, index);
                setRoleFormat(index, end - index, SuHighlightRole::Number);
                index = end;
            }
            else
            {
                index = numberEnd(text, index);
            }
            continue;
        }
        if (character.isDigit())
        {
            const int end = numberEnd(text, index);
            if (formatRoles)
            {
                setRoleFormat(index, end - index, SuHighlightRole::Number);
            }
            index = end;
            continue;
        }

        if (character.isLetter())
        {
            int end = index + 1;
            while (end < text.size() && (text.at(end).isLetterOrNumber() || text.at(end) == QLatin1Char { '_' }))
            {
                ++end;
            }
            const QString token = text.mid(index, end - index);
            if (formatRoles && (token == QStringLiteral("true") || token == QStringLiteral("false") ||
                                token == QStringLiteral("null")))
            {
                setRoleFormat(index, end - index, SuHighlightRole::Builtin);
            }
            index = end;
            continue;
        }

        ++index;
    }
}

QT_END_NAMESPACE
