// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuEditorTheme.h"
#include "SuGlobal.h"
#include "SuTextHighlight.h"

#include <QList>
#include <QSyntaxHighlighter>
#include <QVector>

QT_BEGIN_NAMESPACE

class QTextDocument;

/**
 * @class SuHighlighter
 * @brief The common base for editor highlighters: a QSyntaxHighlighter plus an editor theme.
 *
 * @details A highlighter only changes QTextCharFormat ranges; it never edits the document or
 * the undo stack. Language backends derive from this class and apply roles through
 * setRoleFormat(). The lexical fallbacks and the tree-sitter engine share this seam.
 */
class GUSU_EXPORT SuHighlighter : public QSyntaxHighlighter
{
    Q_OBJECT
public:
    explicit SuHighlighter(QTextDocument* document);
    ~SuHighlighter() override;

    const SuEditorTheme& theme() const;
    void setTheme(const SuEditorTheme& theme);
    /// Sets the theme without a full document pass; a viewport-driven caller refreshes the
    /// visible blocks itself. Used by stateless large-file fallbacks.
    void setThemeWithoutRehighlight(const SuEditorTheme& theme);

    /// False when this backend cannot highlight the document (no grammar, query or parse); the
    /// caller then keeps its fallback.
    virtual bool isAvailable() const;

    /**
     * @brief Limits role formatting to a block range while the lexer state keeps advancing.
     *
     * @details A large document cannot afford a full formatting pass on open. The highlighter
     * still walks every block on the initial pass (so multi-line states stay correct), but only
     * blocks in @p firstBlock..@p lastBlock get QTextCharFormat ranges. Pass -1 for both to
     * disable the restriction and format the whole document. Callers refresh the range with
     * refreshVisibleBlocks(), which only formats visible blocks not already cached.
     */
    void setViewportBlockRange(int firstBlock, int lastBlock);
    void clearViewportBlockRange();
    bool hasViewportBlockRange() const;

    /// Re-applies formats only to visible blocks in the current viewport range that have not
    /// been formatted since the last invalidation.
    void refreshVisibleBlocks();

    /// Drops the per-block formatting cache; the next refresh re-applies the visible range.
    void invalidateViewportFormatCache();

    /**
     * @brief Runs one full highlighting pass and returns the roles it applied.
     *
     * @details A consumer that needs the colours somewhere else (the diff view highlights a
     * snapshot and maps it onto its own display rows) asks for the roles instead of reading
     * QTextCharFormat ranges back. The pass uses the current theme for the document itself; the
     * returned spans are theme-independent. Recording is enabled only for this call, so normal
     * editing pays nothing.
     */
    SuTextHighlightSpans highlightPass();

protected:
    /**
     * @brief Applies the whitespace glyph colour for @p text.
     *
     * @details Qt paints visible spaces/tabs with the character format of the whitespace
     * itself. Language highlighters call this after their syntax roles so every visible
     * whitespace glyph uses the faded comment colour; the language role stays on the
     * surrounding tokens. The format is not recorded as a role span (diff snapshots only
     * replay syntax roles).
     */
    void highlightBlock(const QString& text) override;

    /// Applies @p role's format to a UTF-16 range; empty/invalid ranges are ignored.
    void setRoleFormat(int start, int length, SuHighlightRole role);

    /// The same as setRoleFormat(), with the range forced bold on top of the role's own style.
    /// Markdown headings and `**strong**` spans need weight without giving up their syntax role.
    void setRoleFormat(int start, int length, SuHighlightRole role, bool bold);

    /// True when @p blockNumber is inside the active viewport range, or no range is active.
    bool formatsBlock(int blockNumber) const;

private:
    SuEditorTheme mTheme;
    SuTextHighlightSpans mRoleSpans;
    bool mRecordingRoleSpans { false };
    int mViewportFirstBlock { -1 };
    int mViewportLastBlock { -1 };
    QVector<quint8> mViewportFormattedBlocks;
};

QT_END_NAMESPACE
