// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"

#include <QList>
#include <QObject>
#include <QPointer>

QT_BEGIN_NAMESPACE

class QTextDocument;
class SuDocumentSyntax;
class SuFoldingControllerPrivate;

/**
 * @struct SuFoldRange
 * @brief One foldable construct, in UTF-16 positions and document blocks.
 *
 * @details `start` is the first visible position (the line that stays on screen, usually the
 * opening brace); `end` is exclusive. Folding hides `startBlock + 1` through `endBlock - 1`, so
 * both the opening and the closing line stay visible. A comment paragraph, a `@fold_full` range
 * (YAML nested values), a `@fold_suite` range (Python suites anchored at their header) or a
 * `@comment_fold_full` range sets `keepLastLine` to false: only its first line stays, the rest
 * is hidden. `isComment` lets the editor fold or unfold only comments without touching code
 * folds.
 */
struct SuFoldRange
{
    int start { 0 };
    int end { 0 };
    int startBlock { 0 };
    int endBlock { 0 };
    bool keepLastLine { true };
    bool isComment { false };
};

/**
 * @struct SuFoldMarker
 * @brief What the viewer's gutter and inline placeholder need to show one fold.
 *
 * @details `start` is the UTF-16 position of the range's first character and keys the collapsed
 * state. The viewer places the inline "..." at the end of the first line, so `endBlock` tells it
 * how far the hidden range reaches when it previews the hidden lines on hover; `keepLastLine`
 * tells the viewer whether that last block stays visible (a closing brace) or is hidden too.
 */
struct SuFoldMarker
{
    int block { -1 };
    bool collapsed { false };
    int start { -1 };
    int endBlock { -1 };
    bool keepLastLine { true };

    bool operator==(const SuFoldMarker& other) const
    {
        return block == other.block && collapsed == other.collapsed && start == other.start &&
               endBlock == other.endBlock && keepLastLine == other.keepLastLine;
    }
};

/**
 * @class SuFoldingController
 * @brief The fold ranges of one document, their collapsed state and the block visibility.
 *
 * @details It is another consumer of the document's SuDocumentSyntax: the `"folds"` query is
 * language data, the ranges are recomputed on every `changed(generation)` and the collapsed
 * state is keyed by the range's start position, so an edit after a folded construct keeps it
 * folded (an edit before it moves the start and unfolds it).
 *
 * The controller applies visibility through `QTextBlock::setVisible()`, which the plain text
 * layout honours. It never edits text and never touches the undo stack.
 *
 * @par Rebuild timing
 * The folds query scans the whole tree, so running it synchronously on every keystroke is a
 * measurable part of the edit latency. An edit only marks the ranges stale: the rebuild runs on
 * a short single-shot timer (coalescing a burst of edits into one pass), and every method that
 * reads or changes fold state flushes a pending rebuild first. The fold operation the user is
 * performing therefore always sees the current tree; only the gutter markers may trail typing
 * by the rebuild delay. Above the syntax-size cap there is no tree; the controller falls back
 * to brace/comment or indentation ranges (per the language's FoldFallback), computes them on a
 * worker thread from one captured document text and applies them on the GUI thread when the
 * revision is still current.
 */
class GUSU_EXPORT SuFoldingController : public QObject
{
    Q_OBJECT
public:
    /// Documents with more blocks than this skip the four bulk fold commands. Applying
    /// visibility to a 200k-line file and rebuilding its layout is not an interactive
    /// operation; local folds and Fold At Cursor remain available.
    static constexpr int BulkFoldBlockLimit = 20000;

    SuFoldingController(QTextDocument* document, SuDocumentSyntax* syntax, QObject* parent = nullptr);
    ~SuFoldingController() override;

    /// True when the document has a tree and a folds query, or a size-capped session uses the
    /// brace/indentation fallback.
    bool isAvailable() const;

    const QList<SuFoldRange>& ranges() const;

    /// One marker per foldable first line, in block order.
    QList<SuFoldMarker> markers() const;

    bool isCollapsed(const SuFoldRange& range) const;

    /// The range whose first line is @p blockNumber (the outermost when several share it).
    const SuFoldRange* rangeStartingAt(int blockNumber) const;

    /// The smallest range containing @p blockNumber, or nullptr.
    const SuFoldRange* rangeAt(int blockNumber) const;

    /// Folds the range at @p blockNumber: its own first line first, else the innermost range
    /// containing it. Returns the range when it folded something.
    const SuFoldRange* foldAt(int blockNumber);

    /// Unfolds the smallest collapsed range containing @p blockNumber.
    const SuFoldRange* unfoldAt(int blockNumber);

    /// Toggles the range whose first line is @p blockNumber.
    const SuFoldRange* toggleAt(int blockNumber);

    /// Unfolds whatever hides @p utf16Position.
    void unfoldPosition(int utf16Position);

    void foldAll();
    void unfoldAll();

    /// Folds every comment range, leaving code folds exactly as they are.
    void foldComments();
    /// Unfolds every collapsed comment range, leaving code folds exactly as they are.
    void unfoldComments();

    /// True when at least one range is currently collapsed.
    bool hasCollapsed() const;
    /// True when at least one fold range is a comment (paragraph or block comment).
    bool hasCommentRanges() const;
    /// True when at least one comment range is currently collapsed.
    bool hasCollapsedComments() const;
    /// False when the document is too large for the global fold commands.
    bool supportsBulkOperations() const;

signals:
    void changed();

private:
    SuFoldingControllerPrivate* impl;
};

QT_END_NAMESPACE
