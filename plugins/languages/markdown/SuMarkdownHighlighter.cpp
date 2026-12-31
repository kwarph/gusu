// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuMarkdownHighlighter.h"

#include <QPlainTextEdit>
#include <QTextDocument>

QT_BEGIN_NAMESPACE

namespace
{

constexpr int FenceState = 1;

bool fenceMarker(const QString& text, int* start, int* run)
{
    int index = 0;
    while (index < text.size() && index < 3 && text.at(index) == QLatin1Char { ' ' })
    {
        ++index;
    }
    if (index >= text.size())
    {
        return false;
    }
    const QChar marker = text.at(index);
    if (marker != QLatin1Char { '`' } && marker != QLatin1Char { '~' })
    {
        return false;
    }
    const int markerStart = index;
    while (index < text.size() && text.at(index) == marker)
    {
        ++index;
    }
    if (index - markerStart < 3)
    {
        return false;
    }
    if (start)
    {
        *start = markerStart;
    }
    if (run)
    {
        *run = index - markerStart;
    }
    return true;
}

bool headingMarker(const QString& text, int* markerStart, int* markerLength, int* textStart, int* textEnd)
{
    int index = 0;
    while (index < text.size() && index < 3 && text.at(index) == QLatin1Char { ' ' })
    {
        ++index;
    }
    if (index >= text.size() || text.at(index) != QLatin1Char { '#' })
    {
        return false;
    }
    const int start = index;
    while (index < text.size() && text.at(index) == QLatin1Char { '#' })
    {
        ++index;
    }
    const int length = index - start;
    if (length < 1 || length > 6)
    {
        return false;
    }
    if (index < text.size() && text.at(index) != QLatin1Char { ' ' } && text.at(index) != QLatin1Char { '\t' })
    {
        return false;
    }
    while (index < text.size() && (text.at(index) == QLatin1Char { ' ' } || text.at(index) == QLatin1Char { '\t' }))
    {
        ++index;
    }
    int end = text.size();
    while (end > index && text.at(end - 1) == QLatin1Char { ' ' })
    {
        --end;
    }
    if (markerStart)
    {
        *markerStart = start;
    }
    if (markerLength)
    {
        *markerLength = length;
    }
    if (textStart)
    {
        *textStart = index;
    }
    if (textEnd)
    {
        *textEnd = end;
    }
    return true;
}

bool isRule(const QString& text)
{
    QString compact;
    for (const QChar character : text)
    {
        if (character.isSpace())
        {
            continue;
        }
        if (character != QLatin1Char { '-' } && character != QLatin1Char { '*' } && character != QLatin1Char { '_' })
        {
            return false;
        }
        if (compact.isEmpty())
        {
            compact.append(character);
        }
        else if (compact.at(0) != character)
        {
            return false;
        }
    }
    return compact.size() >= 3;
}

bool listMarker(const QString& text, int* markerStart, int* markerEnd, int* contentStart)
{
    int index = 0;
    while (index < text.size() && (text.at(index) == QLatin1Char { ' ' } || text.at(index) == QLatin1Char { '\t' }))
    {
        ++index;
    }
    const int start = index;
    if (index < text.size() &&
        (text.at(index) == QLatin1Char { '-' } || text.at(index) == QLatin1Char { '*' } ||
         text.at(index) == QLatin1Char { '+' }))
    {
        ++index;
        if (index < text.size() && (text.at(index) == QLatin1Char { ' ' } || text.at(index) == QLatin1Char { '\t' }))
        {
            if (markerStart)
            {
                *markerStart = start;
            }
            if (markerEnd)
            {
                *markerEnd = index;
            }
            if (contentStart)
            {
                *contentStart = index + 1;
            }
            return true;
        }
        return false;
    }

    const int digitsStart = index;
    while (index < text.size() && text.at(index).isDigit())
    {
        ++index;
    }
    if (index == digitsStart || index >= text.size() || text.at(index) != QLatin1Char { '.' })
    {
        return false;
    }
    ++index;
    if (index >= text.size() || (text.at(index) != QLatin1Char { ' ' } && text.at(index) != QLatin1Char { '\t' }))
    {
        return false;
    }
    if (markerStart)
    {
        *markerStart = start;
    }
    if (markerEnd)
    {
        *markerEnd = index;
    }
    if (contentStart)
    {
        *contentStart = index + 1;
    }
    return true;
}

} // namespace

SuMarkdownHighlighter::SuMarkdownHighlighter(QTextDocument* document) :
    SuHighlighter { document }
{
}

void SuMarkdownHighlighter::highlightBlock(const QString& text)
{
    const bool format = formatsBlock(currentBlock().blockNumber());
    const bool inFence = previousBlockState() == FenceState;

    int fenceStart = -1;
    int fenceRun = 0;
    const bool fence = fenceMarker(text, &fenceStart, &fenceRun);

    if (inFence)
    {
        if (fence && format)
        {
            setRoleFormat(fenceStart, fenceRun, SuHighlightRole::Comment);
        }
        else if (format)
        {
            setRoleFormat(0, text.size(), SuHighlightRole::String);
        }
        setCurrentBlockState(fence ? 0 : FenceState);
        SuHighlighter::highlightBlock(text);
        return;
    }

    if (fence)
    {
        if (format)
        {
            setRoleFormat(0, text.size(), SuHighlightRole::Comment);
        }
        setCurrentBlockState(FenceState);
        SuHighlighter::highlightBlock(text);
        return;
    }
    setCurrentBlockState(0);

    int markerStart = 0;
    int markerLength = 0;
    int textStart = 0;
    int textEnd = 0;
    if (headingMarker(text, &markerStart, &markerLength, &textStart, &textEnd))
    {
        if (format)
        {
            setRoleFormat(markerStart, markerLength, SuHighlightRole::Keyword);
            if (textEnd > textStart)
            {
                // code-host-style headings are bold; keep the Type colour and add weight.
                setRoleFormat(textStart, textEnd - textStart, SuHighlightRole::Type, true);
            }
        }
        highlightInline(text, textStart, textEnd, format, true, SuHighlightRole::Type);
        SuHighlighter::highlightBlock(text);
        return;
    }

    if (isRule(text))
    {
        if (format)
        {
            setRoleFormat(0, text.size(), SuHighlightRole::Keyword);
        }
        SuHighlighter::highlightBlock(text);
        return;
    }

    int quoteStart = 0;
    while (quoteStart < text.size() && (text.at(quoteStart) == QLatin1Char { ' ' } || text.at(quoteStart) == QLatin1Char { '\t' }))
    {
        ++quoteStart;
    }
    if (quoteStart < text.size() && text.at(quoteStart) == QLatin1Char { '>' })
    {
        if (format)
        {
            setRoleFormat(quoteStart, 1, SuHighlightRole::Keyword);
            if (text.size() > quoteStart + 1)
            {
                setRoleFormat(quoteStart + 1, text.size() - quoteStart - 1, SuHighlightRole::Comment);
            }
        }
        SuHighlighter::highlightBlock(text);
        return;
    }

    int listStart = 0;
    int listEnd = 0;
    int contentStart = 0;
    if (listMarker(text, &listStart, &listEnd, &contentStart))
    {
        if (format)
        {
            setRoleFormat(listStart, listEnd - listStart, SuHighlightRole::Keyword);
        }
        highlightInline(text, contentStart, text.size(), format);
        SuHighlighter::highlightBlock(text);
        return;
    }

    highlightInline(text, 0, text.size(), format);
    SuHighlighter::highlightBlock(text);
}

void SuMarkdownHighlighter::highlightStrong(int start, int length, bool format, SuHighlightRole baseRole)
{
    if (!format || length <= 0)
    {
        return;
    }
    // Bold plain text first; the nested spans below repaint their own role on top, still bold.
    setRoleFormat(start, length, baseRole, true);
}

void SuMarkdownHighlighter::highlightInline(const QString& text,
                                            int start,
                                            int end,
                                            bool format,
                                            bool bold,
                                            SuHighlightRole baseRole)
{
    int index = qBound(0, start, text.size());
    end = qBound(index, end, text.size());

    while (index < end)
    {
        const QChar character = text.at(index);

        if (character == QLatin1Char { '\\' })
        {
            index += 2;
            continue;
        }

        if (character == QLatin1Char { '`' })
        {
            const int close = text.indexOf(QLatin1Char { '`' }, index + 1);
            const int tokenEnd = close >= 0 && close < end ? close + 1 : index + 1;
            if (format)
            {
                setRoleFormat(index, tokenEnd - index, SuHighlightRole::String, bold);
            }
            index = tokenEnd;
            continue;
        }

        if (character == QLatin1Char { '!' } && index + 1 < end && text.at(index + 1) == QLatin1Char { '[' })
        {
            if (format)
            {
                setRoleFormat(index, 1, SuHighlightRole::Keyword, bold);
            }
            ++index;
            continue;
        }

        if (character == QLatin1Char { '[' })
        {
            const int closeBracket = text.indexOf(QLatin1Char { ']' }, index + 1);
            if (closeBracket > index && closeBracket < end && closeBracket + 1 < end &&
                text.at(closeBracket + 1) == QLatin1Char { '(' })
            {
                const int closeParen = text.indexOf(QLatin1Char { ')' }, closeBracket + 2);
                if (closeParen > closeBracket + 1 && closeParen < end)
                {
                    if (format)
                    {
                        setRoleFormat(index + 1, closeBracket - index - 1, SuHighlightRole::Function, bold);
                        setRoleFormat(closeBracket + 2, closeParen - closeBracket - 2, SuHighlightRole::String, bold);
                    }
                    index = closeParen + 1;
                    continue;
                }
            }
            ++index;
            continue;
        }

        if (character == QLatin1Char { '*' } || character == QLatin1Char { '_' } ||
            character == QLatin1Char { '~' })
        {
            int run = 1;
            while (index + run < end && text.at(index + run) == character)
            {
                ++run;
            }
            if ((character == QLatin1Char { '*' } || character == QLatin1Char { '_' }) && run == 2)
            {
                // Markdown strong emphasis: paint both markers and recurse so the content keeps
                // its syntax colours while becoming bold. A marker without a pair stays a marker.
                int close = -1;
                for (int candidate = index + 2; candidate + 1 < end; ++candidate)
                {
                    if (text.at(candidate) == QLatin1Char { '\\' })
                    {
                        ++candidate;
                        continue;
                    }
                    if (text.at(candidate) == character && text.at(candidate + 1) == character)
                    {
                        close = candidate;
                        break;
                    }
                }
                if (close > index + 2)
                {
                    if (format)
                    {
                        setRoleFormat(index, 2, SuHighlightRole::Keyword);
                        setRoleFormat(close, 2, SuHighlightRole::Keyword);
                    }
                    highlightStrong(index + 2, close - index - 2, format, baseRole);
                    highlightInline(text, index + 2, close, format, true, baseRole);
                    index = close + 2;
                    continue;
                }
            }
            if (format && (run == 1 || run == 2 || (character == QLatin1Char { '~' } && run == 2)))
            {
                setRoleFormat(index, run, SuHighlightRole::Keyword);
            }
            index += run;
            continue;
        }

        if (character == QLatin1Char { '<' })
        {
            const int close = text.indexOf(QLatin1Char { '>' }, index + 1);
            if (close > index && close < end)
            {
                if (format)
                {
                    setRoleFormat(index, close + 1 - index, SuHighlightRole::String, bold);
                }
                index = close + 1;
                continue;
            }
        }

        if (character == QLatin1Char { '|' })
        {
            if (format)
            {
                setRoleFormat(index, 1, SuHighlightRole::Operator, bold);
            }
            ++index;
            continue;
        }

        ++index;
    }
}

SuTextHighlightSpans SuMarkdownHighlighter::highlightSnapshot(const QString& text)
{
    if (text.isEmpty())
    {
        return {};
    }

    QTextDocument document;
    document.setPlainText(text);
    auto* layout = new QPlainTextDocumentLayout { &document };
    document.setDocumentLayout(layout);
    SuMarkdownHighlighter highlighter { &document };
    return highlighter.highlightPass();
}

QT_END_NAMESPACE
