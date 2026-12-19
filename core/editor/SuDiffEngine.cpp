// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuDiffEngine.h"

#include <QStringList>

#include <algorithm>
#include <vector>

QT_BEGIN_NAMESPACE

namespace
{
constexpr int MaxEditDistance = 2000;
constexpr qint64 MaxWorkSteps = 20'000'000;

enum class EditKind
{
    Equal,
    Delete,
    Insert
};

struct Edit
{
    EditKind kind { EditKind::Equal };
    int left { -1 };
    int right { -1 };
};

QStringList splitLines(const QString& text)
{
    if (text.isEmpty())
    {
        return {};
    }

    QStringList lines = text.split(QLatin1Char { '\n' });
    // A trailing newline is a line terminator, not an extra empty line. Keeping it would make
    // "a\n" and "a" differ only by the terminator.
    if (lines.size() > 1 && lines.constLast().isEmpty())
    {
        lines.removeLast();
    }
    return lines;
}

QString normalizedKey(const QString& text, const SuDiffOptions& options)
{
    QString key = text;
    if (options.ignoreWhitespace)
    {
        QString collapsed;
        collapsed.reserve(key.size());
        bool inWhitespace = false;
        for (const QChar character : std::as_const(key))
        {
            const bool whitespace = character == QLatin1Char { ' ' } || character == QLatin1Char { '\t' };
            if (whitespace)
            {
                if (!inWhitespace)
                {
                    collapsed.append(QLatin1Char { ' ' });
                    inWhitespace = true;
                }
                continue;
            }
            inWhitespace = false;
            collapsed.append(character);
        }
        key = collapsed;
    }

    if (options.ignoreCase)
    {
        key = key.toCaseFolded();
    }
    return key;
}

QList<Edit> diffMiddle(const QStringList& leftKeys,
                       const QStringList& rightKeys,
                       int leftStart,
                       int leftEnd,
                       int rightStart,
                       int rightEnd,
                       bool* coarse)
{
    const int n = leftEnd - leftStart;
    const int m = rightEnd - rightStart;
    QList<Edit> edits;
    if (n == 0)
    {
        for (int index = 0; index < m; ++index)
        {
            edits.append({ EditKind::Insert, leftStart, rightStart + index });
        }
        return edits;
    }
    if (m == 0)
    {
        for (int index = 0; index < n; ++index)
        {
            edits.append({ EditKind::Delete, leftStart + index, rightStart });
        }
        return edits;
    }

    const int max = n + m;
    std::vector<int> frontier(static_cast<size_t>(2 * max + 3), 0);
    const int offset = max + 1;
    std::vector<std::vector<int>> trace;
    bool found = false;
    qint64 work = 0;

    for (int distance = 0; distance <= max; ++distance)
    {
        // The band keeps only the diagonals this distance can reach; a full frontier per
        // distance would be quadratic in the file size.
        std::vector<int> band(static_cast<size_t>(2 * distance + 3), 0);
        for (int k = -distance - 1; k <= distance + 1; ++k)
        {
            band[static_cast<size_t>(k + distance + 1)] = frontier[static_cast<size_t>(offset + k)];
        }
        trace.push_back(std::move(band));

        for (int k = -distance; k <= distance; k += 2)
        {
            ++work;
            int leftIndex = k == -distance || (k != distance && frontier[offset + k - 1] < frontier[offset + k + 1]) ?
                                frontier[offset + k + 1] :
                                frontier[offset + k - 1] + 1;
            int rightIndex = leftIndex - k;
            while (leftIndex < n && rightIndex < m &&
                   leftKeys.at(leftStart + leftIndex) == rightKeys.at(rightStart + rightIndex))
            {
                ++leftIndex;
                ++rightIndex;
                ++work;
            }
            frontier[offset + k] = leftIndex;
            if (leftIndex >= n && rightIndex >= m)
            {
                found = true;
                break;
            }
        }

        if (found)
        {
            break;
        }
        if (distance >= MaxEditDistance || work > MaxWorkSteps)
        {
            *coarse = true;
            return {};
        }
    }

    if (!found)
    {
        *coarse = true;
        return {};
    }

    int x = n;
    int y = m;
    for (int distance = static_cast<int>(trace.size()) - 1; distance >= 0; --distance)
    {
        const std::vector<int>& band = trace[static_cast<size_t>(distance)];
        const auto valueAt = [&band, distance](int k)
        {
            const int index = k + distance + 1;
            if (index < 0 || index >= static_cast<int>(band.size()))
            {
                return 0;
            }
            return band[static_cast<size_t>(index)];
        };

        const int k = x - y;
        int previousK = 0;
        if (k == -distance || (k != distance && valueAt(k - 1) < valueAt(k + 1)))
        {
            previousK = k + 1;
        }
        else
        {
            previousK = k - 1;
        }

        const int previousX = valueAt(previousK);
        const int previousY = previousX - previousK;
        while (x > previousX && y > previousY)
        {
            edits.append({ EditKind::Equal, leftStart + x - 1, rightStart + y - 1 });
            --x;
            --y;
        }

        if (distance == 0)
        {
            break;
        }

        if (x == previousX)
        {
            edits.append({ EditKind::Insert, leftStart + previousX, rightStart + y - 1 });
            --y;
        }
        else
        {
            edits.append({ EditKind::Delete, leftStart + x - 1, rightStart + previousY });
            --x;
        }
    }

    std::reverse(edits.begin(), edits.end());
    return edits;
}

void appendContext(
    QList<SuDiffRow>& rows, const QStringList& leftLines, const QStringList& rightLines, int left, int right, int count)
{
    for (int index = 0; index < count; ++index)
    {
        SuDiffRow row;
        row.kind = SuDiffRowKind::Context;
        row.leftLine = left + index;
        row.rightLine = right + index;
        row.leftText = leftLines.at(left + index);
        row.rightText = rightLines.at(right + index);
        rows.append(row);
    }
}

void appendCoarseMiddle(QList<SuDiffRow>& rows,
                        const QStringList& leftLines,
                        const QStringList& rightLines,
                        int leftStart,
                        int leftEnd,
                        int rightStart,
                        int rightEnd)
{
    const int leftCount = leftEnd - leftStart;
    const int rightCount = rightEnd - rightStart;
    const int paired = std::min(leftCount, rightCount);
    for (int index = 0; index < paired; ++index)
    {
        SuDiffRow row;
        row.kind = SuDiffRowKind::Changed;
        row.leftLine = leftStart + index;
        row.rightLine = rightStart + index;
        row.leftText = leftLines.at(row.leftLine);
        row.rightText = rightLines.at(row.rightLine);
        rows.append(row);
    }
    for (int index = paired; index < leftCount; ++index)
    {
        SuDiffRow row;
        row.kind = SuDiffRowKind::Removed;
        row.leftLine = leftStart + index;
        row.leftText = leftLines.at(row.leftLine);
        rows.append(row);
    }
    for (int index = paired; index < rightCount; ++index)
    {
        SuDiffRow row;
        row.kind = SuDiffRowKind::Added;
        row.rightLine = rightStart + index;
        row.rightText = rightLines.at(row.rightLine);
        rows.append(row);
    }
}

void appendEditRows(QList<SuDiffRow>& rows,
                    const QStringList& leftLines,
                    const QStringList& rightLines,
                    const QList<Edit>& edits,
                    int leftStart,
                    int leftEnd,
                    int rightStart,
                    int rightEnd,
                    bool coarse)
{
    if (coarse)
    {
        appendCoarseMiddle(rows, leftLines, rightLines, leftStart, leftEnd, rightStart, rightEnd);
        return;
    }

    int index = 0;
    while (index < edits.size())
    {
        const Edit& edit = edits.at(index);
        if (edit.kind == EditKind::Equal)
        {
            SuDiffRow row;
            row.kind = SuDiffRowKind::Context;
            row.leftLine = edit.left;
            row.rightLine = edit.right;
            row.leftText = leftLines.at(edit.left);
            row.rightText = rightLines.at(edit.right);
            rows.append(row);
            ++index;
            continue;
        }

        // Collect one changed run, then pair removals and insertions as Changed rows. The
        // leftovers are pure Added/Removed rows; this keeps a replacement one visual row.
        QList<int> removed;
        QList<int> added;
        while (index < edits.size() && edits.at(index).kind != EditKind::Equal)
        {
            const Edit& change = edits.at(index);
            if (change.kind == EditKind::Delete)
            {
                removed.append(change.left);
            }
            else if (change.kind == EditKind::Insert)
            {
                added.append(change.right);
            }
            ++index;
        }

        const int paired = std::min(removed.size(), added.size());
        for (int pair = 0; pair < paired; ++pair)
        {
            SuDiffRow row;
            row.kind = SuDiffRowKind::Changed;
            row.leftLine = removed.at(pair);
            row.rightLine = added.at(pair);
            row.leftText = leftLines.at(row.leftLine);
            row.rightText = rightLines.at(row.rightLine);
            rows.append(row);
        }
        for (int leftover = paired; leftover < removed.size(); ++leftover)
        {
            SuDiffRow row;
            row.kind = SuDiffRowKind::Removed;
            row.leftLine = removed.at(leftover);
            row.leftText = leftLines.at(row.leftLine);
            rows.append(row);
        }
        for (int leftover = paired; leftover < added.size(); ++leftover)
        {
            SuDiffRow row;
            row.kind = SuDiffRowKind::Added;
            row.rightLine = added.at(leftover);
            row.rightText = rightLines.at(row.rightLine);
            rows.append(row);
        }
    }
}

QList<SuDiffHunk> groupHunks(const QList<SuDiffRow>& rows, int contextLines)
{
    QList<int> changed;
    for (int index = 0; index < rows.size(); ++index)
    {
        if (rows.at(index).kind != SuDiffRowKind::Context)
        {
            changed.append(index);
        }
    }
    if (changed.isEmpty())
    {
        return {};
    }

    const int context = std::max(0, contextLines);
    QList<SuDiffHunk> hunks;
    int firstChanged = changed.first();
    int lastChanged = firstChanged;
    for (int index = 1; index < changed.size(); ++index)
    {
        if (changed.at(index) - lastChanged - 1 <= 2 * context)
        {
            lastChanged = changed.at(index);
            continue;
        }

        SuDiffHunk hunk;
        hunk.firstRow = std::max(0, firstChanged - context);
        hunk.rowCount = std::min(static_cast<int>(rows.size()) - 1, lastChanged + context) - hunk.firstRow + 1;
        for (int row = hunk.firstRow; row < hunk.firstRow + hunk.rowCount; ++row)
        {
            if (hunk.leftLine < 0 && rows.at(row).leftLine >= 0)
            {
                hunk.leftLine = rows.at(row).leftLine;
            }
            if (hunk.rightLine < 0 && rows.at(row).rightLine >= 0)
            {
                hunk.rightLine = rows.at(row).rightLine;
            }
        }
        hunks.append(hunk);

        firstChanged = changed.at(index);
        lastChanged = firstChanged;
    }

    SuDiffHunk hunk;
    hunk.firstRow = std::max(0, firstChanged - context);
    hunk.rowCount = std::min(static_cast<int>(rows.size()) - 1, lastChanged + context) - hunk.firstRow + 1;
    for (int row = hunk.firstRow; row < hunk.firstRow + hunk.rowCount; ++row)
    {
        if (hunk.leftLine < 0 && rows.at(row).leftLine >= 0)
        {
            hunk.leftLine = rows.at(row).leftLine;
        }
        if (hunk.rightLine < 0 && rows.at(row).rightLine >= 0)
        {
            hunk.rightLine = rows.at(row).rightLine;
        }
    }
    hunks.append(hunk);
    return hunks;
}
} // namespace

SuDiffResult SuDiffEngine::compute(const QString& left, const QString& right, const SuDiffOptions& options)
{
    SuDiffResult result;
    const QStringList leftLines = splitLines(left);
    const QStringList rightLines = splitLines(right);

    QStringList leftKeys;
    leftKeys.reserve(leftLines.size());
    for (const QString& line : leftLines)
    {
        leftKeys.append(normalizedKey(line, options));
    }
    QStringList rightKeys;
    rightKeys.reserve(rightLines.size());
    for (const QString& line : rightLines)
    {
        rightKeys.append(normalizedKey(line, options));
    }

    int prefix = 0;
    while (prefix < leftLines.size() && prefix < rightLines.size() && leftKeys.at(prefix) == rightKeys.at(prefix))
    {
        ++prefix;
    }

    int suffix = 0;
    while (suffix < leftLines.size() - prefix && suffix < rightLines.size() - prefix &&
           leftKeys.at(leftLines.size() - 1 - suffix) == rightKeys.at(rightLines.size() - 1 - suffix))
    {
        ++suffix;
    }

    appendContext(result.rows, leftLines, rightLines, 0, 0, prefix);

    const int leftStart = prefix;
    const int leftEnd = leftLines.size() - suffix;
    const int rightStart = prefix;
    const int rightEnd = rightLines.size() - suffix;
    bool coarse = false;
    const QList<Edit> edits = diffMiddle(leftKeys, rightKeys, leftStart, leftEnd, rightStart, rightEnd, &coarse);
    appendEditRows(result.rows, leftLines, rightLines, edits, leftStart, leftEnd, rightStart, rightEnd, coarse);
    result.coarse = coarse;

    if (suffix > 0)
    {
        appendContext(result.rows, leftLines, rightLines, leftEnd, rightEnd, suffix);
    }

    for (const SuDiffRow& row : std::as_const(result.rows))
    {
        switch (row.kind)
        {
        case SuDiffRowKind::Added:
            ++result.stats.added;
            break;
        case SuDiffRowKind::Removed:
            ++result.stats.removed;
            break;
        case SuDiffRowKind::Changed:
            ++result.stats.changed;
            break;
        case SuDiffRowKind::Context:
            break;
        }
    }

    result.hunks = groupHunks(result.rows, options.contextLines);
    return result;
}

QT_END_NAMESPACE
