// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuSyntaxSelection.h"

#include "SuSyntaxTree.h"

#include <QChar>
#include <QString>
#include <QVector>

#include <tree_sitter/api.h>

QT_BEGIN_NAMESPACE

namespace
{
SuSelectionRange rangeOfNode(const SuSyntaxTree& tree, TSNode node)
{
    return { tree.utf16PositionFromByte(ts_node_start_byte(node)), tree.utf16PositionFromByte(ts_node_end_byte(node)) };
}

QChar characterAt(const QString& text, int position)
{
    return position >= 0 && position < text.size() ? text.at(position) : QChar {};
}

QChar childDelimiter(const SuSyntaxTree& tree, const QString& text, TSNode child)
{
    return characterAt(text, tree.utf16PositionFromByte(ts_node_start_byte(child)));
}

bool isOpeningBracket(QChar character)
{
    return character == QLatin1Char { '{' } || character == QLatin1Char { '[' } || character == QLatin1Char { '(' };
}

bool isClosingBracket(QChar character)
{
    return character == QLatin1Char { '}' } || character == QLatin1Char { ']' } || character == QLatin1Char { ')' };
}

bool isQuote(QChar character)
{
    return character == QLatin1Char { '"' } || character == QLatin1Char { '\'' } || character == QLatin1Char { '`' };
}

QChar closingBracket(QChar opening)
{
    switch (opening.unicode())
    {
    case '{':
        return QLatin1Char { '}' };
    case '[':
        return QLatin1Char { ']' };
    case '(':
        return QLatin1Char { ')' };
    default:
        return {};
    }
}

QChar openingBracket(QChar closing)
{
    switch (closing.unicode())
    {
    case '}':
        return QLatin1Char { '{' };
    case ']':
        return QLatin1Char { '[' };
    case ')':
        return QLatin1Char { '(' };
    default:
        return {};
    }
}

std::optional<SuSelectionRange> rangeBetween(const SuSyntaxTree& tree, TSNode open, TSNode close)
{
    const int start = tree.utf16PositionFromByte(ts_node_end_byte(open));
    const int end = tree.utf16PositionFromByte(ts_node_start_byte(close));
    if (start < 0 || end <= start)
    {
        return std::nullopt;
    }
    return SuSelectionRange { start, end };
}

std::optional<SuSelectionRange>
pairInChildren(const SuSyntaxTree& tree, const QString& text, TSNode node, quint32 delimiterByte)
{
    const int count = static_cast<int>(ts_node_child_count(node));
    QVector<TSNode> children;
    children.reserve(count);
    int clicked = -1;
    for (int index = 0; index < count; ++index)
    {
        const TSNode child = ts_node_child(node, static_cast<uint32_t>(index));
        children.append(child);
        if (ts_node_start_byte(child) == delimiterByte)
        {
            clicked = index;
        }
    }
    if (clicked < 0)
    {
        return std::nullopt;
    }

    const QChar delimiter = childDelimiter(tree, text, children.at(clicked));
    const auto siblingCharacter = [&](int index)
    {
        return childDelimiter(tree, text, children.at(index));
    };

    if (isOpeningBracket(delimiter))
    {
        const QChar closing = closingBracket(delimiter);
        int depth = 0;
        for (int index = clicked + 1; index < count; ++index)
        {
            const QChar character = siblingCharacter(index);
            if (character == delimiter)
            {
                ++depth;
            }
            else if (character == closing)
            {
                if (depth == 0)
                {
                    return rangeBetween(tree, children.at(clicked), children.at(index));
                }
                --depth;
            }
        }
    }
    else if (isClosingBracket(delimiter))
    {
        const QChar opening = openingBracket(delimiter);
        int depth = 0;
        for (int index = clicked - 1; index >= 0; --index)
        {
            const QChar character = siblingCharacter(index);
            if (character == delimiter)
            {
                ++depth;
            }
            else if (character == opening)
            {
                if (depth == 0)
                {
                    return rangeBetween(tree, children.at(index), children.at(clicked));
                }
                --depth;
            }
        }
    }
    else if (isQuote(delimiter))
    {
        for (int index = clicked + 1; index < count; ++index)
        {
            if (siblingCharacter(index) == delimiter)
            {
                return rangeBetween(tree, children.at(clicked), children.at(index));
            }
        }
        for (int index = clicked - 1; index >= 0; --index)
        {
            if (siblingCharacter(index) == delimiter)
            {
                return rangeBetween(tree, children.at(index), children.at(clicked));
            }
        }
    }

    return std::nullopt;
}

/// Fallback when a grammar does not expose the delimiters as direct children: use the node
/// boundaries themselves, but only when the clicked delimiter is one of those boundaries.
std::optional<SuSelectionRange>
pairAtNodeBoundaries(const SuSyntaxTree& tree, const QString& text, TSNode node, int position)
{
    const SuSelectionRange range = rangeOfNode(tree, node);
    if (range.end - range.start < 2)
    {
        return std::nullopt;
    }

    const QChar first = characterAt(text, range.start);
    const QChar last = characterAt(text, range.end - 1);
    if (isQuote(first) && first == last && (position == range.start || position == range.end - 1))
    {
        if (range.end - range.start > 2)
        {
            return SuSelectionRange { range.start + 1, range.end - 1 };
        }
        return std::nullopt;
    }
    if (isOpeningBracket(first) && closingBracket(first) == last &&
        (position == range.start || position == range.end - 1))
    {
        if (range.end - range.start > 2)
        {
            return SuSelectionRange { range.start + 1, range.end - 1 };
        }
        return std::nullopt;
    }
    return std::nullopt;
}
} // namespace

std::optional<SuSelectionRange> suExpandedSelection(const SuSyntaxTree& tree, int start, int end)
{
    const TSTree* parseTree = tree.tree();
    if (!parseTree || start < 0 || end < start)
    {
        return std::nullopt;
    }

    const quint32 startByte = tree.byteOffsetFromUtf16(start);
    const quint32 endByte = tree.byteOffsetFromUtf16(end);
    TSNode node = ts_node_named_descendant_for_byte_range(ts_tree_root_node(parseTree), startByte, endByte);
    while (!ts_node_is_null(node) && ts_node_start_byte(node) == startByte && ts_node_end_byte(node) == endByte)
    {
        node = ts_node_parent(node);
    }
    if (ts_node_is_null(node))
    {
        return std::nullopt;
    }

    const SuSelectionRange range = rangeOfNode(tree, node);
    if (range.start == start && range.end == end)
    {
        return std::nullopt;
    }
    return range;
}

std::optional<SuSelectionRange> suPairContentSelection(const SuSyntaxTree& tree, int position)
{
    const TSTree* parseTree = tree.tree();
    const QString& text = tree.text();
    if (!parseTree || position < 0 || position >= text.size())
    {
        return std::nullopt;
    }

    const QChar delimiter = text.at(position);
    if (!isOpeningBracket(delimiter) && !isClosingBracket(delimiter) && !isQuote(delimiter))
    {
        return std::nullopt;
    }

    const quint32 delimiterByte = tree.byteOffsetFromUtf16(position);
    const quint32 delimiterEndByte = tree.byteOffsetFromUtf16(position + 1);
    TSNode token = ts_node_descendant_for_byte_range(ts_tree_root_node(parseTree), delimiterByte, delimiterEndByte);
    if (ts_node_is_null(token))
    {
        return std::nullopt;
    }

    for (TSNode node = token; !ts_node_is_null(node); node = ts_node_parent(node))
    {
        if (auto pair = pairInChildren(tree, text, node, delimiterByte))
        {
            return pair;
        }
        if (auto pair = pairAtNodeBoundaries(tree, text, node, position))
        {
            return pair;
        }
    }
    return std::nullopt;
}

QT_END_NAMESPACE
