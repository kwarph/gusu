// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"

#include <QList>
#include <QString>

QT_BEGIN_NAMESPACE

/**
 * @struct SuDiffOptions
 * @brief Comparison options for the line diff.
 *
 * @details @c contextLines is the hunk grouping radius; the view may still show the complete
 * file. The comparison options normalize the two sides for matching only; the row texts keep
 * the original bytes.
 */
struct SuDiffOptions
{
    int contextLines { 3 };
    bool ignoreWhitespace { false };
    bool ignoreCase { false };
};

/// What one aligned diff row represents.
enum class SuDiffRowKind
{
    Context,
    /// The left pane is empty and the right pane has the line.
    Added,
    /// The left pane has the line and the right pane is empty.
    Removed,
    /// Both panes have a line; the pair is shown as one replaced line.
    Changed
};

/**
 * @struct SuDiffRow
 * @brief One displayed row of a side-by-side diff.
 *
 * @details @c leftLine/@c rightLine are 0-based source line numbers, or -1 for the pane that
 * has no line on this row. The texts never include the newline.
 */
struct SuDiffRow
{
    SuDiffRowKind kind { SuDiffRowKind::Context };
    int leftLine { -1 };
    int rightLine { -1 };
    QString leftText;
    QString rightText;
};

/// A contiguous changed region plus its context rows.
struct SuDiffHunk
{
    int firstRow { 0 };
    int rowCount { 0 };
    int leftLine { -1 };
    int rightLine { -1 };
};

/// Row counts by kind; @c changed pairs one removed with one added line.
struct SuDiffStats
{
    int added { 0 };
    int removed { 0 };
    int changed { 0 };
};

/**
 * @struct SuDiffResult
 * @brief The complete output of one comparison.
 *
 * @details @c coarse is true when the engine hit its edit-distance or work budget and fell
 * back to pairing the remaining lines instead of a minimal script. @c tooLarge is reserved for
 * the model's input caps; the engine itself always computes.
 */
struct SuDiffResult
{
    QList<SuDiffRow> rows;
    QList<SuDiffHunk> hunks;
    SuDiffStats stats;
    bool coarse { false };
    bool tooLarge { false };
    QString error;
};

/**
 * @class SuDiffEngine
 * @brief Pure line diff: two texts -> aligned rows, hunks and statistics.
 *
 * @details The engine is a value-only helper: it splits both inputs into lines, normalizes them
 * for matching, computes a deterministic Myers line diff, and groups changed rows into hunks.
 * It has no QObject, file or VCS dependency and is safe to call from any thread as long as the
 * caller owns its inputs. Large comparisons fall back to a coarse pairing when the edit
 * distance or the work budget is exceeded; the caller sees @c SuDiffResult::coarse.
 */
class GUSU_EXPORT SuDiffEngine
{
public:
    /**
     * @brief Compares @p left and @p right line by line.
     * @details A trailing newline does not create an extra empty line, so `"a\n"` and `"a"`
     * compare equal; an empty text has no lines. CRLF is normalized to `\n` by the caller (or
     * by the model's text snapshot); the engine treats a `\r` at the end of a line as part of
     * the line text and therefore as a difference.
     */
    static SuDiffResult compute(const QString& left, const QString& right, const SuDiffOptions& options = {});
};

QT_END_NAMESPACE
