// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuYamlHighlighter.h"

#include <QTextBlock>
#include <QTextDocument>

QT_BEGIN_NAMESPACE

namespace
{
int quotedEnd(const QString& text, int quotePosition)
{
    const QChar quote = text.at(quotePosition);
    int index = quotePosition + 1;
    while (index < text.size())
    {
        const QChar character = text.at(index);
        if (quote == QLatin1Char { '\'' } && character == QLatin1Char { '\'' })
        {
            if (index + 1 < text.size() && text.at(index + 1) == QLatin1Char { '\'' })
            {
                index += 2;
                continue;
            }
            return index + 1;
        }
        if (quote == QLatin1Char { '"' } && character == QLatin1Char { '\\' })
        {
            index += 2;
            continue;
        }
        if (character == quote)
        {
            return index + 1;
        }
        ++index;
    }
    return text.size();
}

int findCommentStart(const QString& text, int start)
{
    int index = start;
    while (index < text.size())
    {
        const QChar character = text.at(index);
        if (character == QLatin1Char { '\'' } || character == QLatin1Char { '"' })
        {
            index = quotedEnd(text, index);
            continue;
        }
        if (character == QLatin1Char { '#' } && (index == 0 || text.at(index - 1).isSpace()))
        {
            return index;
        }
        ++index;
    }
    return -1;
}

int findMappingColon(const QString& text, int start, int end)
{
    int index = start;
    while (index < end)
    {
        const QChar character = text.at(index);
        if (character == QLatin1Char { '\'' } || character == QLatin1Char { '"' })
        {
            index = quotedEnd(text, index);
            continue;
        }
        if (character == QLatin1Char { ':' } && (index + 1 >= end || text.at(index + 1).isSpace()))
        {
            return index;
        }
        ++index;
    }
    return -1;
}

int leadingIndent(const QString& text, int* firstNonSpace = nullptr)
{
    int index = 0;
    int indent = 0;
    while (index < text.size())
    {
        const QChar character = text.at(index);
        if (character == QLatin1Char { ' ' })
        {
            ++indent;
        }
        else if (character == QLatin1Char { '\t' })
        {
            indent += 4 - (indent % 4);
        }
        else
        {
            break;
        }
        ++index;
    }
    if (firstNonSpace)
    {
        *firstNonSpace = index;
    }
    return indent;
}

/// True when the line ends in a YAML block scalar indicator (`|` or `>` plus optional
/// chomping/indent modifiers), possibly after a mapping key, sequence dash, anchor or tag.
bool isBlockScalarHeader(const QString& text)
{
    int end = text.size();
    const int commentStart = findCommentStart(text, 0);
    if (commentStart >= 0)
    {
        end = commentStart;
    }
    while (end > 0 && text.at(end - 1).isSpace())
    {
        --end;
    }
    int position = 0;
    while (position < end && text.at(position).isSpace())
    {
        ++position;
    }
    if (position >= end)
    {
        return false;
    }

    // A block scalar can be the value of a mapping key or of a sequence item.
    if (text.at(position) == QLatin1Char { '-' } && (position + 1 >= end || text.at(position + 1).isSpace()))
    {
        ++position;
        while (position < end && text.at(position).isSpace())
        {
            ++position;
        }
    }
    int valueStart = position;
    const int colon = findMappingColon(text, position, end);
    if (colon >= 0)
    {
        valueStart = colon + 1;
        while (valueStart < end && text.at(valueStart).isSpace())
        {
            ++valueStart;
        }
    }

    // Node properties may precede the indicator (`key: &anchor |`, `key: !tag |`).
    while (valueStart < end && (text.at(valueStart) == QLatin1Char { '!' } || text.at(valueStart) == QLatin1Char { '&' }))
    {
        while (valueStart < end && !text.at(valueStart).isSpace())
        {
            ++valueStart;
        }
        while (valueStart < end && text.at(valueStart).isSpace())
        {
            ++valueStart;
        }
    }
    if (valueStart >= end || (text.at(valueStart) != QLatin1Char { '|' } && text.at(valueStart) != QLatin1Char { '>' }))
    {
        return false;
    }
    int tokenEnd = valueStart + 1;
    while (tokenEnd < end &&
           (text.at(tokenEnd) == QLatin1Char { '-' } || text.at(tokenEnd) == QLatin1Char { '+' } ||
            text.at(tokenEnd).isDigit()))
    {
        ++tokenEnd;
    }
    while (tokenEnd < end && text.at(tokenEnd).isSpace())
    {
        ++tokenEnd;
    }
    return tokenEnd == end;
}

bool startsWithAt(const QString& text, int position, int end, QLatin1String marker)
{
    return end - position == marker.size() && text.mid(position, marker.size()) == marker;
}

bool isNumber(const QString& token)
{
    if (token.isEmpty())
    {
        return false;
    }
    int index = 0;
    if (token.at(index) == QLatin1Char { '+' } || token.at(index) == QLatin1Char { '-' })
    {
        ++index;
    }
    if (index >= token.size())
    {
        return false;
    }

    const auto consumeDigits = [&token, &index](bool allowHex) -> bool
    {
        bool sawDigit = false;
        while (index < token.size())
        {
            const QChar character = token.at(index);
            if (character.isDigit())
            {
                sawDigit = true;
                ++index;
                continue;
            }
            if (allowHex && ((character >= QLatin1Char { 'a' } && character <= QLatin1Char { 'f' }) ||
                             (character >= QLatin1Char { 'A' } && character <= QLatin1Char { 'F' })))
            {
                sawDigit = true;
                ++index;
                continue;
            }
            if (character == QLatin1Char { '_' })
            {
                ++index;
                continue;
            }
            break;
        }
        return sawDigit;
    };

    if (index + 1 < token.size() && token.at(index) == QLatin1Char { '0' } &&
        (token.at(index + 1) == QLatin1Char { 'x' } || token.at(index + 1) == QLatin1Char { 'X' }))
    {
        index += 2;
        return consumeDigits(true) && index == token.size();
    }
    if (!consumeDigits(false))
    {
        return false;
    }
    if (index < token.size() && token.at(index) == QLatin1Char { '.' })
    {
        ++index;
        if (!consumeDigits(false))
        {
            return false;
        }
    }
    if (index < token.size() && (token.at(index) == QLatin1Char { 'e' } || token.at(index) == QLatin1Char { 'E' }))
    {
        ++index;
        if (index < token.size() && (token.at(index) == QLatin1Char { '+' } || token.at(index) == QLatin1Char { '-' }))
        {
            ++index;
        }
        if (!consumeDigits(false))
        {
            return false;
        }
    }
    return index == token.size();
}

bool isBooleanOrNull(const QString& token)
{
    return token.compare(QLatin1String { "true" }, Qt::CaseInsensitive) == 0 ||
           token.compare(QLatin1String { "false" }, Qt::CaseInsensitive) == 0 ||
           token.compare(QLatin1String { "null" }, Qt::CaseInsensitive) == 0 || token == QLatin1String { "~" };
}
} // namespace

SuYamlHighlighter::SuYamlHighlighter(QTextDocument* document) :
    SuHighlighter { document }
{
    if (document)
    {
        // Formatting itself bumps QTextDocument::revision(), so a content edit is the only
        // reliable invalidation signal for the block-scalar prefix cache.
        connect(document, &QTextDocument::contentsChange, this, [this](int, int, int)
        {
            invalidateBlockScalarCache();
        });
    }
}

SuYamlHighlighter::~SuYamlHighlighter()
{
    // QSyntaxHighlighter's destructor clears formats and can emit contentsChange while this
    // object's derived members are already gone. Drop the document connections before that.
    if (QTextDocument* target = document())
    {
        QObject::disconnect(target, nullptr, this, nullptr);
    }
}

void SuYamlHighlighter::invalidateBlockScalarCache()
{
    mBlockScalarContent.clear();
    mBlockScalarScannedBlocks = 0;
    mBlockScalarActiveIndent = -1;
}

void SuYamlHighlighter::highlightBlock(const QString& text)
{
    if (text.trimmed().isEmpty())
    {
        SuHighlighter::highlightBlock(text);
        return;
    }
    if (isBlockScalarContent(currentBlock().blockNumber()))
    {
        // Block scalar bodies are literal text; leave the block unformatted.
        SuHighlighter::highlightBlock(text);
        return;
    }
    const bool formatRoles = formatsBlock(currentBlock().blockNumber());
    // Leave the block state untouched (default -1): a stateless fallback must not report a
    // state change, or QSyntaxHighlighter would walk the rest of the document on each refresh.
    scanBlock(text, formatRoles);
    SuHighlighter::highlightBlock(text);
}

bool SuYamlHighlighter::isBlockScalarContent(int blockNumber)
{
    QTextDocument* target = document();
    if (!target || blockNumber < 0)
    {
        return false;
    }
    if (mBlockScalarContent.size() != target->blockCount())
    {
        mBlockScalarContent.clear();
        mBlockScalarContent.resize(target->blockCount());
        mBlockScalarContent.fill(0);
        mBlockScalarScannedBlocks = 0;
        mBlockScalarActiveIndent = -1;
    }
    if (blockNumber >= mBlockScalarScannedBlocks)
    {
        scanBlockScalarThrough(blockNumber);
    }
    return mBlockScalarContent.value(blockNumber, 0) != 0;
}

void SuYamlHighlighter::scanBlockScalarThrough(int lastBlock)
{
    QTextDocument* target = document();
    if (!target)
    {
        return;
    }

    QTextBlock block = target->findBlockByNumber(mBlockScalarScannedBlocks);
    while (block.isValid() && block.blockNumber() <= lastBlock)
    {
        const int number = block.blockNumber();
        const QString line = block.text();
        int firstNonSpace = 0;
        const int indent = leadingIndent(line, &firstNonSpace);
        const bool blank = firstNonSpace == line.size();
        if (mBlockScalarActiveIndent >= 0)
        {
            if (blank || indent > mBlockScalarActiveIndent)
            {
                mBlockScalarContent[number] = 1;
                mBlockScalarScannedBlocks = number + 1;
                block = block.next();
                continue;
            }
            mBlockScalarActiveIndent = -1;
        }
        if (!blank && (line.contains(QLatin1Char { '|' }) || line.contains(QLatin1Char { '>' })) &&
            isBlockScalarHeader(line))
        {
            mBlockScalarActiveIndent = indent;
        }
        mBlockScalarScannedBlocks = number + 1;
        block = block.next();
    }
}

void SuYamlHighlighter::scanValue(const QString& text, int start, int end, bool formatRoles)
{
    int index = start;
    while (index < end)
    {
        while (index < end && text.at(index).isSpace())
        {
            ++index;
        }
        if (index >= end)
        {
            break;
        }

        const QChar character = text.at(index);
        if (character == QLatin1Char { '&' } || character == QLatin1Char { '*' })
        {
            int tokenEnd = index + 1;
            while (tokenEnd < end && !text.at(tokenEnd).isSpace() && text.at(tokenEnd) != QLatin1Char { ',' } &&
                   text.at(tokenEnd) != QLatin1Char { ']' } && text.at(tokenEnd) != QLatin1Char { '}' })
            {
                ++tokenEnd;
            }
            if (formatRoles)
            {
                setRoleFormat(index, tokenEnd - index, SuHighlightRole::Variable);
            }
            index = tokenEnd;
            continue;
        }
        if (character == QLatin1Char { '!' })
        {
            int tokenEnd = index + 1;
            while (tokenEnd < end && !text.at(tokenEnd).isSpace())
            {
                ++tokenEnd;
            }
            if (formatRoles)
            {
                setRoleFormat(index, tokenEnd - index, SuHighlightRole::Type);
            }
            index = tokenEnd;
            continue;
        }
        if (character == QLatin1Char { '\'' } || character == QLatin1Char { '"' })
        {
            const int tokenEnd = qMin(end, quotedEnd(text, index));
            if (formatRoles)
            {
                setRoleFormat(index, tokenEnd - index, SuHighlightRole::String);
            }
            index = tokenEnd;
            continue;
        }
        if (character == QLatin1Char { '[' } || character == QLatin1Char { '{' } || character == QLatin1Char { ',' } ||
            character == QLatin1Char { ']' } || character == QLatin1Char { '}' })
        {
            // Flow collections are a deliberate limit of this fallback.
            break;
        }

        int plainEnd = end;
        while (plainEnd > index && text.at(plainEnd - 1).isSpace())
        {
            --plainEnd;
        }
        if (plainEnd > index)
        {
            const QString token = text.mid(index, plainEnd - index);
            SuHighlightRole role = SuHighlightRole::String;
            if (isBooleanOrNull(token))
            {
                role = SuHighlightRole::Builtin;
            }
            else if (isNumber(token))
            {
                role = SuHighlightRole::Number;
            }
            if (formatRoles)
            {
                setRoleFormat(index, plainEnd - index, role);
            }
        }
        break;
    }
}

void SuYamlHighlighter::scanBlock(const QString& text, bool formatRoles)
{
    int firstNonSpace = 0;
    while (firstNonSpace < text.size() &&
           (text.at(firstNonSpace) == QLatin1Char { ' ' } || text.at(firstNonSpace) == QLatin1Char { '\t' }))
    {
        ++firstNonSpace;
    }

    if (firstNonSpace == text.size())
    {
        return;
    }

    const int commentStart = findCommentStart(text, firstNonSpace);
    const int codeEnd = commentStart >= 0 ? commentStart : text.size();
    const auto formatComment = [&]()
    {
        if (commentStart >= 0 && formatRoles)
        {
            setRoleFormat(commentStart, text.size() - commentStart, SuHighlightRole::Comment);
        }
    };

    if (commentStart == firstNonSpace)
    {
        formatComment();
        return;
    }

    if (text.at(firstNonSpace) == QLatin1Char { '%' })
    {
        if (formatRoles)
        {
            setRoleFormat(firstNonSpace, codeEnd - firstNonSpace, SuHighlightRole::Keyword);
        }
        formatComment();
        return;
    }

    int cursor = firstNonSpace;
    if (cursor < codeEnd && text.at(cursor) == QLatin1Char { '-' } &&
        (cursor + 1 >= codeEnd || text.at(cursor + 1).isSpace()))
    {
        ++cursor;
        while (cursor < codeEnd && text.at(cursor).isSpace())
        {
            ++cursor;
        }
    }

    int valueStart = cursor;
    if (cursor < codeEnd)
    {
        const int colon = findMappingColon(text, cursor, codeEnd);
        if (colon >= 0)
        {
            int keyEnd = colon;
            while (keyEnd > cursor && text.at(keyEnd - 1).isSpace())
            {
                --keyEnd;
            }
            if (keyEnd > cursor && formatRoles)
            {
                setRoleFormat(cursor, keyEnd - cursor, SuHighlightRole::Field);
            }
            valueStart = colon + 1;
            while (valueStart < codeEnd && text.at(valueStart).isSpace())
            {
                ++valueStart;
            }
        }
        else if (startsWithAt(text, cursor, codeEnd, QLatin1String { "---" }) ||
                 startsWithAt(text, cursor, codeEnd, QLatin1String { "..." }))
        {
            formatComment();
            return;
        }
    }

    if (valueStart < codeEnd)
    {
        const QChar first = text.at(valueStart);
        if (first == QLatin1Char { '|' } || first == QLatin1Char { '>' })
        {
            if (formatRoles)
            {
                setRoleFormat(valueStart, codeEnd - valueStart, SuHighlightRole::String);
            }
        }
        else
        {
            scanValue(text, valueStart, codeEnd, formatRoles);
        }
    }

    formatComment();
}

QT_END_NAMESPACE
