// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuSyntaxTree.h"

#include <tree_sitter/api.h>

#include <QVector>

#include <algorithm>
#include <utility>

QT_BEGIN_NAMESPACE

namespace
{

QPair<quint32, quint32> advancePoint(const QPair<quint32, quint32>& start, const QByteArray& inserted)
{
    quint32 row = start.first;
    quint32 column = start.second;
    for (const char byte : inserted)
    {
        if (byte == '\n')
        {
            ++row;
            column = 0;
        }
        else
        {
            ++column;
        }
    }
    return { row, column };
}

} // namespace

class SuSyntaxTreePrivate
{
public:
    void buildMaps();
    QPair<quint32, quint32> pointForUtf16(int position) const;

public:
    TSParser* parser { nullptr };
    TSTree* tree { nullptr };
    const TSLanguage* language { nullptr };
    QByteArray source;
    QString text;
    SuSyntaxTree::SourceNormalizer normalizer;
    QVector<QPair<quint32, quint32>> normalizedRanges;
    QVector<int> lineStartUtf16;
    QVector<int> lineStartUtf8;
    bool languageReady { false };
    bool lastResetHitLimit { false };
};

// -----------------------------------------------------------------------------

SuSyntaxTree::SuSyntaxTree(const TSLanguage* language, SourceNormalizer normalizer) :
    impl { new SuSyntaxTreePrivate }
{
    impl->language = language;
    impl->normalizer = std::move(normalizer);
    impl->parser = ts_parser_new();
    if (impl->parser && impl->language)
    {
        const uint32_t abiVersion = ts_language_abi_version(impl->language);
        if (abiVersion >= TREE_SITTER_MIN_COMPATIBLE_LANGUAGE_VERSION && abiVersion <= TREE_SITTER_LANGUAGE_VERSION)
        {
            impl->languageReady = ts_parser_set_language(impl->parser, impl->language);
        }
    }
}

SuSyntaxTree::~SuSyntaxTree()
{
    if (impl->tree)
    {
        ts_tree_delete(impl->tree);
        impl->tree = nullptr;
    }
    if (impl->parser)
    {
        ts_parser_delete(impl->parser);
        impl->parser = nullptr;
    }

    delete impl;
}

bool SuSyntaxTree::reset(const QString& text, int byteLimit)
{
    impl->lastResetHitLimit = false;
    if (!impl->parser || !impl->languageReady)
    {
        return false;
    }

    // UTF-8 never uses fewer bytes than UTF-16 code units. Reject a clearly oversized document
    // before allocating its UTF-8 mirror; large files must open without another full copy.
    if (byteLimit >= 0 && text.size() > byteLimit)
    {
        impl->lastResetHitLimit = true;
        return false;
    }

    QByteArray source = text.toUtf8();
    if (byteLimit >= 0 && source.size() > byteLimit)
    {
        impl->lastResetHitLimit = true;
        return false;
    }

    impl->text = text;
    impl->normalizedRanges.clear();
    if (impl->normalizer)
    {
        const int expectedSize = source.size();
        impl->normalizedRanges = impl->normalizer(source);
        if (source.size() != expectedSize)
        {
            // The normalizer contract is length-preserving; a broken normalizer must not
            // corrupt every offset in the tree.
            source = text.toUtf8();
            impl->normalizedRanges.clear();
        }
    }
    impl->source = source;
    impl->buildMaps();

    TSTree* tree = ts_parser_parse_string(impl->parser, nullptr, impl->source.constData(),
                                          static_cast<uint32_t>(impl->source.size()));
    if (!tree)
    {
        if (impl->tree)
        {
            ts_tree_delete(impl->tree);
            impl->tree = nullptr;
        }
        return false;
    }

    if (impl->tree)
    {
        ts_tree_delete(impl->tree);
    }
    impl->tree = tree;
    return true;
}

bool SuSyntaxTree::lastResetHitLimit() const
{
    return impl && impl->lastResetHitLimit;
}

SuSyntaxTree::EditResult
SuSyntaxTree::applyEdit(int utf16Position, int utf16Removed, const QString& inserted, const QString& fullText)
{
    EditResult result;
    if (!impl->tree || !impl->parser || !impl->languageReady)
    {
        result.fullReparse = true;
        reset(fullText);
        return result;
    }

    const int position = qBound(0, utf16Position, impl->text.size());
    const int removed = qBound(0, utf16Removed, impl->text.size() - position);
    const quint32 startByte = byteOffsetFromUtf16(position);
    const quint32 oldEndByte = byteOffsetFromUtf16(position + removed);
    const auto startPoint = impl->pointForUtf16(position);
    const auto oldEndPoint = impl->pointForUtf16(position + removed);
    const QByteArray insertedBytes = inserted.toUtf8();
    const auto newEndPoint = advancePoint(startPoint, insertedBytes);

    bool touchesNormalizedRange = false;
    for (const QPair<quint32, quint32>& range : std::as_const(impl->normalizedRanges))
    {
        if (startByte < range.second && oldEndByte > range.first)
        {
            touchesNormalizedRange = true;
            break;
        }
    }

    TSInputEdit edit;
    edit.start_byte = startByte;
    edit.old_end_byte = oldEndByte;
    edit.new_end_byte = startByte + static_cast<quint32>(insertedBytes.size());
    edit.start_point = TSPoint { startPoint.first, startPoint.second };
    edit.old_end_point = TSPoint { oldEndPoint.first, oldEndPoint.second };
    edit.new_end_point = TSPoint { newEndPoint.first, newEndPoint.second };

    // The mirror is rebuilt from the authoritative text before normalization: an undo can
    // restore a macro that a previous normalization replaced, so normalizing the old mirror
    // in place would leave holes. Rebuilding is O(n) but the tree parse below stays
    // incremental because every replacement preserves byte length.
    impl->text = fullText;
    impl->source = fullText.toUtf8();
    impl->normalizedRanges.clear();
    if (impl->normalizer)
    {
        const int expectedSize = impl->source.size();
        impl->normalizedRanges = impl->normalizer(impl->source);
        if (impl->source.size() != expectedSize)
        {
            impl->source = fullText.toUtf8();
            impl->normalizedRanges.clear();
        }
    }
    impl->buildMaps();

    if (touchesNormalizedRange)
    {
        // An edit inside a neutralized macro can change how the normalizer rewrites text
        // outside the edited bytes; a full parse is the only safe result.
        TSTree* newTree = ts_parser_parse_string(impl->parser, nullptr, impl->source.constData(),
                                                 static_cast<uint32_t>(impl->source.size()));
        if (impl->tree)
        {
            ts_tree_delete(impl->tree);
        }
        impl->tree = newTree;
        result.fullReparse = true;
        return result;
    }

    ts_tree_edit(impl->tree, &edit);
    TSTree* oldTree = impl->tree;
    TSTree* newTree = ts_parser_parse_string(impl->parser, oldTree, impl->source.constData(),
                                             static_cast<uint32_t>(impl->source.size()));
    if (!newTree)
    {
        ts_tree_delete(impl->tree);
        impl->tree = nullptr;
        result.fullReparse = true;
        return result;
    }

    uint32_t rangeCount = 0;
    TSRange* ranges = ts_tree_get_changed_ranges(oldTree, newTree, &rangeCount);
    if (ranges)
    {
        result.changedByteRanges.reserve(static_cast<int>(rangeCount));
        for (uint32_t index = 0; index < rangeCount; ++index)
        {
            result.changedByteRanges.append({ ranges[index].start_byte, ranges[index].end_byte });
        }
        free(ranges);
    }

    ts_tree_delete(oldTree);
    impl->tree = newTree;
    return result;
}

const TSTree* SuSyntaxTree::tree() const
{
    return impl->tree;
}

const QString& SuSyntaxTree::text() const
{
    return impl->text;
}

quint32 SuSyntaxTree::byteOffsetFromUtf16(int position) const
{
    if (impl->lineStartUtf16.isEmpty())
    {
        return 0;
    }

    const int clamped = qBound(0, position, impl->text.size());
    const auto it = std::upper_bound(impl->lineStartUtf16.cbegin(), impl->lineStartUtf16.cend(), clamped);
    const int line = qMax(0, static_cast<int>(it - impl->lineStartUtf16.cbegin()) - 1);
    const int lineStart = impl->lineStartUtf16.at(line);
    return static_cast<quint32>(impl->lineStartUtf8.at(line) +
                                impl->text.mid(lineStart, clamped - lineStart).toUtf8().size());
}

int SuSyntaxTree::utf16PositionFromByte(quint32 byteOffset) const
{
    if (impl->lineStartUtf8.isEmpty())
    {
        return 0;
    }

    const quint32 clamped = qMin(byteOffset, static_cast<quint32>(impl->source.size()));
    const auto it =
        std::upper_bound(impl->lineStartUtf8.cbegin(), impl->lineStartUtf8.cend(), static_cast<int>(clamped));
    const int line = qMax(0, static_cast<int>(it - impl->lineStartUtf8.cbegin()) - 1);
    const int lineStartByte = impl->lineStartUtf8.at(line);
    const int lineStartUtf16 = impl->lineStartUtf16.at(line);
    return lineStartUtf16 +
           QString::fromUtf8(impl->source.mid(lineStartByte, static_cast<int>(clamped) - lineStartByte)).size();
}

const QVector<QPair<quint32, quint32>>& SuSyntaxTree::normalizedRanges() const
{
    return impl->normalizedRanges;
}

bool SuSyntaxTree::isAvailable() const
{
    return impl->parser != nullptr && impl->languageReady;
}

// -----------------------------------------------------------------------------

void SuSyntaxTreePrivate::buildMaps()
{
    // Called after every edit, so it must not allocate per line. The old implementation ran
    // toUtf8() on every line slice; both maps are plain newline scans now. The normalizer keeps
    // the byte length and never touches line breaks, so the UTF-8 mirror has the same lines as
    // the document text.
    lineStartUtf16.clear();
    lineStartUtf8.clear();
    lineStartUtf16.append(0);
    lineStartUtf8.append(0);

    for (int index = 0; index < text.size(); ++index)
    {
        if (text.at(index) == QLatin1Char { '\n' })
        {
            lineStartUtf16.append(index + 1);
        }
    }
    for (int index = 0; index < source.size(); ++index)
    {
        if (source.at(index) == '\n')
        {
            lineStartUtf8.append(index + 1);
        }
    }

    if (lineStartUtf16.size() != lineStartUtf8.size())
    {
        // A normalizer that is not length/newline preserving would desynchronize the maps;
        // derive the byte offsets from the document text instead of trusting the mirror.
        lineStartUtf8.clear();
        lineStartUtf8.append(0);
        int utf16 = 0;
        int utf8 = 0;
        for (int index = 0; index < text.size(); ++index)
        {
            if (text.at(index) != QLatin1Char { '\n' })
            {
                continue;
            }

            utf8 += text.mid(utf16, index - utf16).toUtf8().size() + 1;
            utf16 = index + 1;
            lineStartUtf8.append(utf8);
        }
    }
}

QPair<quint32, quint32> SuSyntaxTreePrivate::pointForUtf16(int position) const
{
    if (lineStartUtf16.isEmpty())
    {
        return { 0, 0 };
    }

    const int clamped = qBound(0, position, text.size());
    const auto it = std::upper_bound(lineStartUtf16.cbegin(), lineStartUtf16.cend(), clamped);
    const int line = qMax(0, static_cast<int>(it - lineStartUtf16.cbegin()) - 1);
    const int lineStart = lineStartUtf16.at(line);
    const int column = text.mid(lineStart, clamped - lineStart).toUtf8().size();
    return { static_cast<quint32>(line), static_cast<quint32>(column) };
}

QT_END_NAMESPACE
