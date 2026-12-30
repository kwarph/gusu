// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuFoldingController.h"

#include "SuDocumentSyntax.h"
#include "SuSyntaxTree.h"

#include <tree_sitter/api.h>

#include <QTextBlock>
#include <QTextDocument>
#include <QFutureWatcher>
#include <QTimer>
#include <QtConcurrent/QtConcurrentRun>

#include <algorithm>

QT_BEGIN_NAMESPACE

namespace
{

/// A burst of edits is coalesced into one folds query. Long enough to keep typing off the
/// query path, short enough that the gutter catches up while the user pauses.
constexpr int FoldRebuildDelayMs = 100;

/// A comment paragraph needs at least this many consecutive lines to earn a fold marker.
/// Two-line comments are common at the top of small declarations; folding them adds noise
/// without saving much space.
constexpr int CommentFoldMinimumLines = 3;

bool startsWithAtPosition(const QString& text, int position, int end, const QString& prefix)
{
    return !prefix.isEmpty() && end - position >= prefix.size() &&
           QStringView { text }.mid(position, prefix.size()) == QStringView { prefix };
}

/// Indentation-based fold ranges for a size-capped document that is not brace-structured
/// (YAML, CMake, ...).
///
/// A line starts a fold when the next non-blank line is more indented; the range ends at the
/// last line still inside that indent. The entire body is hidden, because the dedented sibling
/// (not the last body line) belongs to the same indentation level as the start line.
QList<SuFoldRange> indentationFoldRanges(const QString& text, int blockCount, const QString& lineCommentPrefix)
{
    QList<SuFoldRange> ranges;

    struct Frame
    {
        int indent { 0 };
        int startBlock { 0 };
        int lastBlock { 0 };
        int startPosition { 0 };
        int lastPosition { 0 };
    };
    QVector<Frame> stack;
    const auto flush = [&ranges](const Frame& frame)
    {
        if (frame.lastBlock <= frame.startBlock)
        {
            return;
        }
        SuFoldRange range;
        range.start = frame.startPosition;
        range.end = frame.lastPosition;
        range.startBlock = frame.startBlock;
        range.endBlock = frame.lastBlock;
        // The closing brace or dedented line is outside this range, so the whole indented body
        // can be hidden; unlike a tree-sitter braced range there is no kept last line.
        range.keepLastLine = false;
        range.isComment = false;
        ranges.append(range);
    };

    // The caller captures one document copy on the GUI thread; the character pass runs here,
    // so it can be moved to a worker without touching the QTextDocument.
    int lineStart = 0;
    for (int blockNumber = 0; blockNumber < blockCount && lineStart <= text.size(); ++blockNumber)
    {
        int lineEnd = text.indexOf(QLatin1Char { '\n' }, lineStart);
        if (lineEnd < 0)
        {
            lineEnd = text.size();
        }

        int firstNonSpace = lineStart;
        int indent = 0;
        while (firstNonSpace < lineEnd)
        {
            const QChar character = text.at(firstNonSpace);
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
            ++firstNonSpace;
        }

        if (firstNonSpace < lineEnd)
        {
            while (!stack.isEmpty() && indent <= stack.last().indent)
            {
                flush(stack.takeLast());
            }
            // Every still-open ancestor contains this line, not just the innermost frame.
            // Keeping only the top frame's end made a parent range stop at its first child
            // (for example a `search_context:` key masking only its `ENV{PATH}:` line) while
            // deeper grandchildren continued below it.
            for (Frame& frame : stack)
            {
                frame.lastBlock = blockNumber;
                frame.lastPosition = lineEnd;
            }
            if (!startsWithAtPosition(text, firstNonSpace, lineEnd, lineCommentPrefix))
            {
                stack.append(Frame { indent, blockNumber, blockNumber, lineStart, lineEnd });
            }
        }
        lineStart = lineEnd + 1;
    }
    while (!stack.isEmpty())
    {
        flush(stack.takeLast());
    }
    return ranges;
}

/// Brace- and comment-aware fold ranges for a size-capped C-like or JSON document.
///
/// The tree-sitter query remains the precise engine. This fallback keeps a 14 MB C++ header or
/// a 400k-line compile_commands.json foldable without parsing: matched `{`/`}` (and `[`/`]` for
/// JSON) ranges keep both brace lines visible, block comments keep their closing line, and
/// consecutive `//` lines form comment paragraphs. Braces inside strings and comments are
/// ignored. C++ preprocessor conditionals fold from `#if`/`#ifdef`/`#ifndef` to `#endif`.
QList<SuFoldRange> braceFoldRanges(const QString& text,
                                   int blockCount,
                                   const QString& lineCommentPrefix,
                                   bool foldBrackets,
                                   bool preprocessorDirectives)
{
    QList<SuFoldRange> ranges;

    struct BraceFrame
    {
        QChar opener;
        int startBlock { 0 };
        int startPosition { 0 };
    };
    QVector<BraceFrame> braces;

    struct PreprocessorFrame
    {
        int startBlock { 0 };
        int startPosition { 0 };
    };
    QVector<PreprocessorFrame> preprocessors;

    struct LineCommentRun
    {
        int startBlock { -1 };
        int endBlock { -1 };
        int startPosition { 0 };
        int endPosition { 0 };
        int count { 0 };
    };
    LineCommentRun commentRun;
    const auto flushLineComments = [&]()
    {
        if (commentRun.count >= CommentFoldMinimumLines && commentRun.endBlock > commentRun.startBlock)
        {
            ranges.append(SuFoldRange { commentRun.startPosition, commentRun.endPosition, commentRun.startBlock,
                                        commentRun.endBlock, false, true });
        }
        commentRun = {};
    };
    const auto addLineComment = [&](int blockNumber, int start, int end)
    {
        if (commentRun.count > 0 && commentRun.endBlock + 1 != blockNumber)
        {
            flushLineComments();
        }
        if (commentRun.count == 0)
        {
            commentRun.startBlock = blockNumber;
            commentRun.startPosition = start;
        }
        commentRun.endBlock = blockNumber;
        commentRun.endPosition = end;
        ++commentRun.count;
    };

    const auto addRange =
        [&ranges](int startPosition, int endPosition, int startBlock, int endBlock, bool keepLastLine, bool isComment)
    {
        // A range must hide at least one line: the kept closing line needs an extra line
        // between the two visible ends.
        const int requiredSpan = keepLastLine ? 2 : 1;
        if (endBlock - startBlock < requiredSpan)
        {
            return;
        }
        ranges.append(SuFoldRange { startPosition, endPosition, startBlock, endBlock, keepLastLine, isComment });
    };

    bool inBlockComment = false;
    int blockCommentDepth = 0;
    int blockCommentStartBlock = -1;
    int blockCommentStartPosition = -1;
    QChar stringQuote;
    bool preprocessorContinuation = false;

    int lineStart = 0;
    for (int blockNumber = 0; blockNumber < blockCount && lineStart <= text.size(); ++blockNumber)
    {
        int lineEnd = text.indexOf(QLatin1Char { '\n' }, lineStart);
        if (lineEnd < 0)
        {
            lineEnd = text.size();
        }

        int firstNonSpace = lineStart;
        while (firstNonSpace < lineEnd &&
               (text.at(firstNonSpace) == QLatin1Char { ' ' } || text.at(firstNonSpace) == QLatin1Char { '\t' }))
        {
            ++firstNonSpace;
        }
        const bool blank = firstNonSpace == lineEnd;

        // A backslash at the end of a preprocessor line continues the directive; the whole
        // continuation is skipped so a macro body cannot unbalance the brace or fold stacks.
        if (preprocessorContinuation)
        {
            int lastNonSpace = lineEnd;
            while (lastNonSpace > lineStart && (text.at(lastNonSpace - 1) == QLatin1Char { ' ' } ||
                                                text.at(lastNonSpace - 1) == QLatin1Char { '\t' } ||
                                                text.at(lastNonSpace - 1) == QLatin1Char { '\r' }))
            {
                --lastNonSpace;
            }
            preprocessorContinuation = lastNonSpace > lineStart && text.at(lastNonSpace - 1) == QLatin1Char { '\\' };
            lineStart = lineEnd + 1;
            continue;
        }

        if (blank)
        {
            flushLineComments();
            lineStart = lineEnd + 1;
            continue;
        }

        // A whole-line comment is grouped with its neighbours into a paragraph fold. It is
        // never scanned for braces, and a blank or code line ends the paragraph.
        if (!inBlockComment && startsWithAtPosition(text, firstNonSpace, lineEnd, lineCommentPrefix))
        {
            addLineComment(blockNumber, firstNonSpace, lineEnd);
            lineStart = lineEnd + 1;
            continue;
        }
        flushLineComments();

        if (preprocessorDirectives && !inBlockComment && text.at(firstNonSpace) == QLatin1Char { '#' })
        {
            int directiveStart = firstNonSpace + 1;
            while (directiveStart < lineEnd &&
                   (text.at(directiveStart) == QLatin1Char { ' ' } || text.at(directiveStart) == QLatin1Char { '\t' }))
            {
                ++directiveStart;
            }
            int directiveEnd = directiveStart;
            while (directiveEnd < lineEnd &&
                   (text.at(directiveEnd).isLetterOrNumber() || text.at(directiveEnd) == QLatin1Char { '_' }))
            {
                ++directiveEnd;
            }
            const QString directive = text.mid(directiveStart, directiveEnd - directiveStart);
            if (directive == QLatin1String { "if" } || directive == QLatin1String { "ifdef" } ||
                directive == QLatin1String { "ifndef" })
            {
                preprocessors.append(PreprocessorFrame { blockNumber, firstNonSpace });
            }
            else if (directive == QLatin1String { "endif" } && !preprocessors.isEmpty())
            {
                const PreprocessorFrame frame = preprocessors.takeLast();
                addRange(frame.startPosition, lineEnd, frame.startBlock, blockNumber, true, false);
            }

            int lastNonSpace = lineEnd;
            while (lastNonSpace > lineStart && (text.at(lastNonSpace - 1) == QLatin1Char { ' ' } ||
                                                text.at(lastNonSpace - 1) == QLatin1Char { '\t' } ||
                                                text.at(lastNonSpace - 1) == QLatin1Char { '\r' }))
            {
                --lastNonSpace;
            }
            preprocessorContinuation = lastNonSpace > lineStart && text.at(lastNonSpace - 1) == QLatin1Char { '\\' };
            lineStart = lineEnd + 1;
            continue;
        }

        int position = lineStart;
        while (position < lineEnd)
        {
            if (inBlockComment)
            {
                if (text.at(position) == QLatin1Char { '/' } && position + 1 < lineEnd &&
                    text.at(position + 1) == QLatin1Char { '*' })
                {
                    ++blockCommentDepth;
                    position += 2;
                    continue;
                }
                if (text.at(position) == QLatin1Char { '*' } && position + 1 < lineEnd &&
                    text.at(position + 1) == QLatin1Char { '/' })
                {
                    --blockCommentDepth;
                    position += 2;
                    if (blockCommentDepth == 0)
                    {
                        inBlockComment = false;
                        addRange(blockCommentStartPosition, position, blockCommentStartBlock, blockNumber, true, true);
                        blockCommentStartBlock = -1;
                    }
                    continue;
                }
                ++position;
                continue;
            }

            if (!stringQuote.isNull())
            {
                if (text.at(position) == QLatin1Char { '\\' } && position + 1 < lineEnd)
                {
                    position += 2;
                    continue;
                }
                if (text.at(position) == stringQuote)
                {
                    stringQuote = QChar {};
                }
                ++position;
                continue;
            }

            const QChar character = text.at(position);
            if (startsWithAtPosition(text, position, lineEnd, lineCommentPrefix))
            {
                break;
            }
            if (character == QLatin1Char { '/' } && position + 1 < lineEnd &&
                text.at(position + 1) == QLatin1Char { '*' })
            {
                inBlockComment = true;
                blockCommentDepth = 1;
                blockCommentStartBlock = blockNumber;
                blockCommentStartPosition = position;
                position += 2;
                continue;
            }
            if (character == QLatin1Char { '"' })
            {
                stringQuote = character;
                ++position;
                continue;
            }
            if (character == QLatin1Char { '\'' })
            {
                // A character literal is skipped, but a Rust lifetime (`'a`) is not a string:
                // only treat the apostrophe as a quote when the closing quote is right there.
                int closing = position + 1;
                if (closing < lineEnd && text.at(closing) == QLatin1Char { '\\' })
                {
                    closing += 2;
                }
                else
                {
                    ++closing;
                }
                if (closing < lineEnd && text.at(closing) == QLatin1Char { '\'' })
                {
                    position = closing + 1;
                    continue;
                }
                ++position;
                continue;
            }
            if (character == QLatin1Char { '{' })
            {
                braces.append(BraceFrame { character, blockNumber, position });
                ++position;
                continue;
            }
            if (character == QLatin1Char { '}' })
            {
                int index = static_cast<int>(braces.size()) - 1;
                while (index >= 0 && braces.at(index).opener != QLatin1Char { '{' })
                {
                    --index;
                }
                if (index >= 0)
                {
                    while (braces.size() > index + 1)
                    {
                        braces.removeLast();
                    }
                    const BraceFrame frame = braces.takeLast();
                    addRange(frame.startPosition, position + 1, frame.startBlock, blockNumber, true, false);
                }
                ++position;
                continue;
            }
            if (foldBrackets && character == QLatin1Char { '[' })
            {
                braces.append(BraceFrame { character, blockNumber, position });
                ++position;
                continue;
            }
            if (foldBrackets && character == QLatin1Char { ']' })
            {
                int index = static_cast<int>(braces.size()) - 1;
                while (index >= 0 && braces.at(index).opener != QLatin1Char { '[' })
                {
                    --index;
                }
                if (index >= 0)
                {
                    while (braces.size() > index + 1)
                    {
                        braces.removeLast();
                    }
                    const BraceFrame frame = braces.takeLast();
                    addRange(frame.startPosition, position + 1, frame.startBlock, blockNumber, true, false);
                }
                ++position;
                continue;
            }
            ++position;
        }

        // A normal C++/JSON string never spans a raw newline; an unterminated quote must not
        // poison the rest of the file.
        stringQuote = QChar {};
        lineStart = lineEnd + 1;
    }

    flushLineComments();
    return ranges;
}

} // namespace

class SuFoldingControllerPrivate
{
public:
    explicit SuFoldingControllerPrivate(SuFoldingController* interface,
                                        QTextDocument* document,
                                        SuDocumentSyntax* syntax);
    ~SuFoldingControllerPrivate();

    void scheduleRebuild();
    void rebuildNow();
    void ensureCurrent();
    void rebuild();
    void startFallbackRebuild();
    void finishRebuild();
    bool usesFallback() const;
    void applyVisibility();
    bool hasRangeStartingAt(int start) const;

public:
    SuFoldingController* owner;

    QPointer<QTextDocument> document;
    QPointer<SuDocumentSyntax> syntax;
    TSQuery* query { nullptr };
    QList<SuFoldRange> ranges;
    QHash<int, bool> collapsed; // keyed by the range's start (UTF-16)
    QTimer* rebuildTimer { nullptr };
    bool rebuildPending { false };
    bool fallbackScanRunning { false };
    bool fallbackRescanRequested { false };
    quint64 fallbackRevision { 0 };
    bool hasHiddenBlocks { false };
};

// -----------------------------------------------------------------------------

SuFoldingController::SuFoldingController(QTextDocument* document, SuDocumentSyntax* syntax, QObject* parent) :
    QObject { parent }, impl { new SuFoldingControllerPrivate { this, document, syntax } }
{
    if (impl->syntax && impl->syntax->isAvailable())
    {
        impl->query = syntax->query(QStringLiteral("folds"));
        if (impl->query)
        {
            impl->rebuildTimer = new QTimer { this };
            impl->rebuildTimer->setSingleShot(true);
            impl->rebuildTimer->setInterval(FoldRebuildDelayMs);
            QObject::connect(impl->rebuildTimer, &QTimer::timeout, this, [this]()
            {
                impl->rebuildNow();
            });
            QObject::connect(syntax, &SuDocumentSyntax::changed, this, [this](quint64)
            {
                impl->scheduleRebuild();
            });
        }
    }
    else if (impl->usesFallback())
    {
        impl->rebuildTimer = new QTimer { this };
        impl->rebuildTimer->setSingleShot(true);
        impl->rebuildTimer->setInterval(FoldRebuildDelayMs);

        QObject::connect(impl->rebuildTimer, &QTimer::timeout, this, [this]()
        {
            impl->rebuildNow();
        });

        // A real editor document has a layout, so contentsChange fires for text edits and not
        // for syntax repaints. The fallback has no syntax session to notify it.
        QObject::connect(document, &QTextDocument::contentsChange, this, [this](int, int, int)
        {
            impl->scheduleRebuild();
        });
    }

    if (impl->usesFallback())
    {
        // The fallback scan is deferred and runs on a worker; the open path must not wait
        // for a 400k-line document to become foldable.
        impl->scheduleRebuild();
    }
    else
    {
        impl->rebuild();
    }
}

SuFoldingController::~SuFoldingController()
{
    delete impl;
}

bool SuFoldingController::isAvailable() const
{
    if (!impl->document || !impl->syntax)
    {
        return false;
    }
    if (impl->syntax->isAvailable())
    {
        return impl->query != nullptr && impl->syntax->tree() && impl->syntax->tree()->tree();
    }
    return impl->usesFallback();
}

const QList<SuFoldRange>& SuFoldingController::ranges() const
{
    const_cast<SuFoldingController*>(this)->impl->ensureCurrent();
    return impl->ranges;
}

QList<SuFoldMarker> SuFoldingController::markers() const
{
    const_cast<SuFoldingController*>(this)->impl->ensureCurrent();
    QList<SuFoldMarker> result;
    for (int index = 0; index < impl->ranges.size();)
    {
        const SuFoldRange& range = impl->ranges.at(index);
        // Same-line captures share the marker; report the folded state if any of them is
        // collapsed, including a comment-only fold that left a sibling range expanded.
        bool collapsed = false;
        int next = index;
        while (next < impl->ranges.size() && impl->ranges.at(next).startBlock == range.startBlock)
        {
            collapsed = collapsed || impl->collapsed.value(impl->ranges.at(next).start, false);
            ++next;
        }
        result.append(SuFoldMarker { range.startBlock, collapsed, range.start, range.endBlock, range.keepLastLine });
        index = next;
    }
    return result;
}

bool SuFoldingController::isCollapsed(const SuFoldRange& range) const
{
    const_cast<SuFoldingController*>(this)->impl->ensureCurrent();
    return impl->collapsed.value(range.start, false);
}

const SuFoldRange* SuFoldingController::rangeStartingAt(int blockNumber) const
{
    const_cast<SuFoldingController*>(this)->impl->ensureCurrent();
    for (const SuFoldRange& range : impl->ranges)
    {
        if (range.startBlock == blockNumber)
        {
            return &range;
        }
    }
    return nullptr;
}

const SuFoldRange* SuFoldingController::rangeAt(int blockNumber) const
{
    const_cast<SuFoldingController*>(this)->impl->ensureCurrent();
    const SuFoldRange* best = nullptr;
    for (const SuFoldRange& range : impl->ranges)
    {
        if (blockNumber < range.startBlock || blockNumber > range.endBlock)
        {
            continue;
        }
        if (!best)
        {
            best = &range;
            continue;
        }
        const int span = range.endBlock - range.startBlock;
        const int bestSpan = best->endBlock - best->startBlock;
        if (span < bestSpan || (span == bestSpan && range.startBlock > best->startBlock))
        {
            best = &range;
        }
    }
    return best;
}

const SuFoldRange* SuFoldingController::foldAt(int blockNumber)
{
    const SuFoldRange* range = rangeStartingAt(blockNumber);
    if (!range)
    {
        range = rangeAt(blockNumber);
    }
    if (!range)
    {
        return nullptr;
    }

    bool folded = false;
    // Several captures can start on the same line (a YAML sequence item and the mapping pair
    // inside it). They have one marker and must fold/unfold together; toggling only the first
    // left the other range hidden after the marker was expanded.
    for (const SuFoldRange& candidate : impl->ranges)
    {
        if (candidate.startBlock != range->startBlock || impl->collapsed.value(candidate.start, false))
        {
            continue;
        }
        impl->collapsed.insert(candidate.start, true);
        folded = true;
    }
    if (folded)
    {
        impl->applyVisibility();
        emit changed();
    }
    return range;
}

const SuFoldRange* SuFoldingController::unfoldAt(int blockNumber)
{
    impl->ensureCurrent();
    const SuFoldRange* range = nullptr;
    for (const SuFoldRange& candidate : impl->ranges)
    {
        if (!impl->collapsed.value(candidate.start, false))
        {
            continue;
        }
        if (blockNumber < candidate.startBlock || blockNumber > candidate.endBlock)
        {
            continue;
        }
        if (!range || (candidate.endBlock - candidate.startBlock) < (range->endBlock - range->startBlock))
        {
            range = &candidate;
        }
    }

    if (range)
    {
        for (const SuFoldRange& candidate : impl->ranges)
        {
            if (candidate.startBlock == range->startBlock)
            {
                impl->collapsed.remove(candidate.start);
            }
        }
        impl->applyVisibility();
        emit changed();
    }
    return range;
}

const SuFoldRange* SuFoldingController::toggleAt(int blockNumber)
{
    const SuFoldRange* range = rangeStartingAt(blockNumber);
    if (!range)
    {
        return nullptr;
    }

    bool collapsed = false;
    for (const SuFoldRange& candidate : impl->ranges)
    {
        if (candidate.startBlock == range->startBlock && impl->collapsed.value(candidate.start, false))
        {
            collapsed = true;
            break;
        }
    }
    if (collapsed)
    {
        for (const SuFoldRange& candidate : impl->ranges)
        {
            if (candidate.startBlock == range->startBlock)
            {
                impl->collapsed.remove(candidate.start);
            }
        }
    }
    else
    {
        for (const SuFoldRange& candidate : impl->ranges)
        {
            if (candidate.startBlock == range->startBlock)
            {
                impl->collapsed.insert(candidate.start, true);
            }
        }
    }
    impl->applyVisibility();
    emit changed();
    return range;
}

void SuFoldingController::unfoldPosition(int utf16Position)
{
    impl->ensureCurrent();
    if (!impl->document)
    {
        return;
    }

    // Revealing a position means every ancestor too: unfolding only the innermost range would
    // leave the line hidden under an outer one.
    const int blockNumber = impl->document->findBlock(qMax(0, utf16Position)).blockNumber();
    bool unfolded = false;
    for (const SuFoldRange& range : impl->ranges)
    {
        if (!impl->collapsed.value(range.start, false))
        {
            continue;
        }
        if (blockNumber < range.startBlock || blockNumber > range.endBlock)
        {
            continue;
        }
        impl->collapsed.remove(range.start);
        unfolded = true;
    }
    if (unfolded)
    {
        impl->applyVisibility();
        emit changed();
    }
}

void SuFoldingController::foldAll()
{
    if (!supportsBulkOperations())
    {
        return;
    }
    impl->ensureCurrent();
    for (const SuFoldRange& range : impl->ranges)
    {
        impl->collapsed.insert(range.start, true);
    }
    impl->applyVisibility();
    emit changed();
}

bool SuFoldingController::hasCollapsed() const
{
    const_cast<SuFoldingController*>(this)->impl->ensureCurrent();
    return !impl->collapsed.isEmpty();
}

bool SuFoldingController::hasCommentRanges() const
{
    const_cast<SuFoldingController*>(this)->impl->ensureCurrent();
    return std::any_of(impl->ranges.cbegin(), impl->ranges.cend(), [](const SuFoldRange& range)
    {
        return range.isComment;
    });
}

bool SuFoldingController::hasCollapsedComments() const
{
    const_cast<SuFoldingController*>(this)->impl->ensureCurrent();
    return std::any_of(impl->ranges.cbegin(), impl->ranges.cend(), [this](const SuFoldRange& range)
    {
        return range.isComment && impl->collapsed.value(range.start, false);
    });
}

void SuFoldingController::foldComments()
{
    if (!supportsBulkOperations())
    {
        return;
    }
    impl->ensureCurrent();
    bool folded = false;
    for (const SuFoldRange& range : impl->ranges)
    {
        if (range.isComment && !impl->collapsed.value(range.start, false))
        {
            impl->collapsed.insert(range.start, true);
            folded = true;
        }
    }
    if (folded)
    {
        impl->applyVisibility();
        emit changed();
    }
}

void SuFoldingController::unfoldComments()
{
    if (!supportsBulkOperations())
    {
        return;
    }
    impl->ensureCurrent();
    bool unfolded = false;
    for (const SuFoldRange& range : impl->ranges)
    {
        if (range.isComment && impl->collapsed.remove(range.start))
        {
            unfolded = true;
        }
    }
    if (unfolded)
    {
        impl->applyVisibility();
        emit changed();
    }
}

void SuFoldingController::unfoldAll()
{
    if (!supportsBulkOperations())
    {
        return;
    }
    impl->ensureCurrent();
    if (impl->collapsed.isEmpty())
    {
        return;
    }
    impl->collapsed.clear();
    impl->applyVisibility();
    emit changed();
}

bool SuFoldingController::supportsBulkOperations() const
{
    return impl->document && impl->document->blockCount() <= BulkFoldBlockLimit;
}

// -----------------------------------------------------------------------------

SuFoldingControllerPrivate::SuFoldingControllerPrivate(SuFoldingController* interface,
                                                       QTextDocument* theDocument,
                                                       SuDocumentSyntax* theSyntax) :
    owner { interface }, document { theDocument }, syntax { theSyntax }
{
}

SuFoldingControllerPrivate::~SuFoldingControllerPrivate()
{
    // Leaving hidden blocks behind would outlive the folding UI: the document is shared and the
    // next consumer (or a newer controller) must start from fully visible text.
    if (!document || !hasHiddenBlocks)
    {
        return;
    }

    bool restored = false;
    for (QTextBlock block = document->begin(); block.isValid(); block = block.next())
    {
        if (!block.isVisible())
        {
            block.setVisible(true);
            restored = true;
        }
    }

    if (restored)
    {
        document->markContentsDirty(0, document->characterCount());
    }
}

void SuFoldingControllerPrivate::scheduleRebuild()
{
    if (usesFallback())
    {
        ++fallbackRevision;
        if (fallbackScanRunning)
        {
            fallbackRescanRequested = true;
        }
    }
    rebuildPending = true;
    // The timer is not restarted per edit: a continuous burst still refreshes the folds once
    // per interval instead of only after the user stops typing.
    if (rebuildTimer && !rebuildTimer->isActive())
    {
        rebuildTimer->start();
    }
}

void SuFoldingControllerPrivate::rebuildNow()
{
    rebuildPending = false;
    if (rebuildTimer)
    {
        rebuildTimer->stop();
    }
    if (usesFallback())
    {
        startFallbackRebuild();
        return;
    }
    rebuild();
}

void SuFoldingControllerPrivate::startFallbackRebuild()
{
    if (!document)
    {
        return;
    }
    if (fallbackScanRunning)
    {
        fallbackRescanRequested = true;
        return;
    }

    fallbackScanRunning = true;
    const quint64 revision = fallbackRevision;
    const QString text = document->toPlainText();
    const int blockCount = document->blockCount();
    const SuTreeSitterLanguage language = syntax ? syntax->language() : SuTreeSitterLanguage {};
    const auto fallback = language.foldFallback;
    const QString lineCommentPrefix = language.lineCommentPrefix;
    const bool foldBrackets = language.foldBrackets;
    const bool foldPreprocessor = language.foldPreprocessor;
    auto* watcher = new QFutureWatcher<QList<SuFoldRange>> { owner };

    QObject::connect(watcher, &QFutureWatcher<QList<SuFoldRange>>::finished, owner, [this, watcher, revision]()
    {
        const QList<SuFoldRange> theRanges = watcher->result();
        watcher->deleteLater();
        fallbackScanRunning = false;

        const bool stale = revision != fallbackRevision;
        if (!stale && document)
        {
            ranges = theRanges;
            finishRebuild();
        }
        if (fallbackRescanRequested || stale)
        {
            fallbackRescanRequested = false;
            if (rebuildTimer && rebuildTimer->isActive())
            {
                rebuildTimer->stop();
                rebuildPending = false;
            }
            startFallbackRebuild();
        }
    });
    watcher->setFuture(
        QtConcurrent::run([text, blockCount, fallback, lineCommentPrefix, foldBrackets, foldPreprocessor]()
    {
        if (fallback == SuTreeSitterLanguage::FoldFallback::Braces)
        {
            return braceFoldRanges(text, blockCount, lineCommentPrefix, foldBrackets, foldPreprocessor);
        }
        return indentationFoldRanges(text, blockCount, lineCommentPrefix);
    }));
}

/// Const accessors call this through const_cast. The tree-sitter mode flushes a pending pass
/// before the read. The size-capped fallback starts a worker and returns the last completed
/// ranges; the UI updates through changed() when the scan finishes.
void SuFoldingControllerPrivate::ensureCurrent()
{
    if (rebuildPending)
    {
        rebuildNow();
    }
}

void SuFoldingControllerPrivate::rebuild()
{
    ranges.clear();

    if (!owner->isAvailable())
    {
        if (!collapsed.isEmpty())
        {
            collapsed.clear();
            applyVisibility();
        }
        emit owner->changed();
        return;
    }

    const SuSyntaxTree* tree = syntax && syntax->isAvailable() ? syntax->tree() : nullptr;
    if (syntax && syntax->isAvailable())
    {
        // QTextDocument::findBlock(position) walks the block list from the start, so calling it
        // twice per capture makes the rebuild quadratic in the document length. The block starts
        // are collected once and searched instead; every capture then costs a binary search.
        QVector<int> blockStarts;
        blockStarts.reserve(document->blockCount());
        for (QTextBlock block = document->begin(); block.isValid(); block = block.next())
        {
            blockStarts.append(block.position());
        }

        const auto blockNumberAt = [&blockStarts](int position)
        {
            if (blockStarts.isEmpty())
            {
                return -1;
            }
            const auto next = std::upper_bound(blockStarts.cbegin(), blockStarts.cend(), position);
            return static_cast<int>(next - blockStarts.cbegin()) - 1;
        };

        // A language can mark line comments with a `@comment` capture. Consecutive single-line
        // comments form one paragraph fold once there are enough of them; a lone `//` line adds no
        // marker. The fold keeps the first line and hides the rest (keepLastLine == false).
        struct CommentLine
        {
            int start { 0 };
            int end { 0 };
            int block { 0 };
        };
        QList<CommentLine> commentLines;
        const QString lineCommentPrefix = syntax ? syntax->language().lineCommentPrefix : QString {};

        TSQueryCursor* cursor = ts_query_cursor_new();
        if (cursor)
        {
            ts_query_cursor_exec(cursor, query, ts_tree_root_node(tree->tree()));

            TSQueryMatch match;
            while (ts_query_cursor_next_match(cursor, &match))
            {
                for (uint32_t index = 0; index < match.capture_count; ++index)
                {
                    const TSNode node = match.captures[index].node;
                    int start = tree->utf16PositionFromByte(ts_node_start_byte(node));
                    const int end = tree->utf16PositionFromByte(ts_node_end_byte(node));
                    if (end <= start)
                    {
                        continue;
                    }

                    int firstBlock = blockNumberAt(start);
                    const int lastBlock = blockNumberAt(qMax(start, end - 1));
                    if (firstBlock < 0)
                    {
                        continue;
                    }

                    uint32_t captureNameLength = 0;
                    const char* captureName =
                        ts_query_capture_name_for_id(query, match.captures[index].index, &captureNameLength);
                    const QString capture = QString::fromLatin1(captureName, int(captureNameLength));

                    if (capture == QLatin1String("comment"))
                    {
                        if (lineCommentPrefix.isEmpty() || firstBlock != lastBlock)
                        {
                            continue;
                        }
                        const QString text = tree->text().mid(start, end - start).trimmed();
                        if (text.startsWith(lineCommentPrefix))
                        {
                            commentLines.append(CommentLine { start, end, firstBlock });
                        }
                        continue;
                    }

                    // `fold` keeps both ends visible (the braces in a braced construct); `fold_full`
                    // hides the last line too, for formats such as YAML where a nested block is
                    // the whole value and has no closing line of its own.
                    // `fold_suite` is a language-neutral suite capture: the range starts at the
                    // captured node's parent (the header owning the suite) and hides the whole
                    // suite. Python uses it so `try` only hides its body, not `except`/`finally`.
                    bool isFold = false;
                    bool keepLastLine = true;
                    bool isComment = false;
                    if (capture == QLatin1String("fold_suite"))
                    {
                        const TSNode header = ts_node_parent(node);
                        if (ts_node_is_null(header))
                        {
                            continue;
                        }
                        start = tree->utf16PositionFromByte(ts_node_start_byte(header));
                        firstBlock = blockNumberAt(start);
                        if (firstBlock < 0)
                        {
                            continue;
                        }
                        isFold = true;
                        keepLastLine = false;
                    }
                    else if (capture == QLatin1String("fold"))
                    {
                        isFold = true;
                    }
                    else if (capture == QLatin1String("fold_full"))
                    {
                        isFold = true;
                        keepLastLine = false;
                    }
                    else if (capture == QLatin1String("comment_fold"))
                    {
                        isFold = true;
                        isComment = true;
                    }
                    else if (capture == QLatin1String("comment_fold_full"))
                    {
                        // A comment-like block with no closing delimiter worth keeping visible,
                        // such as a standalone Python triple-quoted string expression.
                        isFold = true;
                        isComment = true;
                        keepLastLine = false;
                    }
                    if (!isFold)
                    {
                        continue;
                    }

                    const int requiredSpan = keepLastLine ? 2 : 1;
                    if (lastBlock - firstBlock < requiredSpan)
                    {
                        continue;
                    }

                    ranges.append(SuFoldRange { start, end, firstBlock, lastBlock, keepLastLine, isComment });
                }
            }
            ts_query_cursor_delete(cursor);
        }

        std::sort(commentLines.begin(), commentLines.end(), [](const CommentLine& a, const CommentLine& b)
        {
            if (a.block != b.block)
            {
                return a.block < b.block;
            }
            return a.start < b.start;
        });
        commentLines.erase(std::unique(commentLines.begin(), commentLines.end(),
                                       [](const CommentLine& a, const CommentLine& b)
        {
            return a.block == b.block;
        }),
                           commentLines.end());

        QList<CommentLine> paragraph;
        const auto flushParagraph = [&]()
        {
            if (paragraph.size() >= CommentFoldMinimumLines)
            {
                ranges.append(SuFoldRange { paragraph.first().start, paragraph.last().end, paragraph.first().block,
                                            paragraph.last().block, false, true });
            }
            paragraph.clear();
        };

        for (const CommentLine& line : std::as_const(commentLines))
        {
            if (!paragraph.isEmpty() && line.block != paragraph.last().block + 1)
            {
                flushParagraph();
            }
            paragraph.append(line);
        }
        flushParagraph();
    }
    else
    {
        const SuTreeSitterLanguage language = syntax ? syntax->language() : SuTreeSitterLanguage {};
        if (language.foldFallback == SuTreeSitterLanguage::FoldFallback::Braces)
        {
            ranges = braceFoldRanges(document->toPlainText(), document->blockCount(), language.lineCommentPrefix,
                                     language.foldBrackets, language.foldPreprocessor);
        }
        else
        {
            ranges = indentationFoldRanges(document->toPlainText(), document->blockCount(), language.lineCommentPrefix);
        }
    }

    finishRebuild();
}

void SuFoldingControllerPrivate::finishRebuild()
{
    std::sort(ranges.begin(), ranges.end(), [](const SuFoldRange& a, const SuFoldRange& b)
    {
        if (a.startBlock != b.startBlock)
        {
            return a.startBlock < b.startBlock;
        }
        return a.endBlock > b.endBlock;
    });
    ranges.erase(std::unique(ranges.begin(), ranges.end(),
                             [](const SuFoldRange& a, const SuFoldRange& b)
    {
        return a.start == b.start && a.end == b.end;
    }),
                 ranges.end());

    // Folds are keyed by their start position: an edit after the construct keeps them, an edit
    // before it moves the start and drops the state (the construct is still foldable again).
    QList<int> stale;
    for (auto it = collapsed.cbegin(); it != collapsed.cend(); ++it)
    {
        if (!hasRangeStartingAt(it.key()))
        {
            stale.append(it.key());
        }
    }
    for (int start : stale)
    {
        collapsed.remove(start);
    }

    applyVisibility();
    emit owner->changed();
}

bool SuFoldingControllerPrivate::usesFallback() const
{
    return document && syntax && !syntax->isAvailable() && syntax->isSizeCapped();
}

void SuFoldingControllerPrivate::applyVisibility()
{
    if (!document)
    {
        return;
    }
    if (collapsed.isEmpty() && !hasHiddenBlocks)
    {
        return;
    }
    const int blockCount = document->blockCount();
    QVector<bool> hidden(blockCount, false);
    for (const SuFoldRange& range : ranges)
    {
        if (!collapsed.value(range.start, false))
        {
            continue;
        }
        // Keep the first line (the opening brace) and, for braced constructs, the last line
        // (the closing brace) visible. A comment paragraph hides all but its first line.
        const int lastHidden = range.keepLastLine ? range.endBlock - 1 : range.endBlock;
        for (int block = range.startBlock + 1; block <= lastHidden && block < blockCount; ++block)
        {
            hidden[block] = true;
        }
    }

    bool visibilityChanged = false;
    bool anyHidden = false;
    int number = 0;
    for (QTextBlock block = document->begin(); block.isValid(); block = block.next(), ++number)
    {
        const bool visible = !hidden.value(number, false);
        anyHidden = anyHidden || !visible;
        if (block.isVisible() != visible)
        {
            block.setVisible(visible);
            visibilityChanged = true;
        }
    }

    if (visibilityChanged)
    {
        document->markContentsDirty(0, document->characterCount());
    }
    hasHiddenBlocks = anyHidden;
}

bool SuFoldingControllerPrivate::hasRangeStartingAt(int start) const
{
    for (const SuFoldRange& range : ranges)
    {
        if (range.start == start)
        {
            return true;
        }
    }
    return false;
}

QT_END_NAMESPACE
