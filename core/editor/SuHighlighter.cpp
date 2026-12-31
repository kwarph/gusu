// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuHighlighter.h"

#include <QTextBlock>
#include <QTextCharFormat>
#include <QTextDocument>

QT_BEGIN_NAMESPACE

SuHighlighter::SuHighlighter(QTextDocument* document) :
    QSyntaxHighlighter { document }
{
    if (document)
    {
        connect(document, &QTextDocument::contentsChange, this, [this](int, int, int)
        {
            invalidateViewportFormatCache();
        });
    }
}

SuHighlighter::~SuHighlighter()
{
    // The document may emit contentsChange while the base QSyntaxHighlighter destructor clears
    // formats; derived members are already gone by then, so drop our connections first.
    if (QTextDocument* target = document())
    {
        QObject::disconnect(target, nullptr, this, nullptr);
    }
}

const SuEditorTheme& SuHighlighter::theme() const
{
    return mTheme;
}

bool SuHighlighter::isAvailable() const
{
    return true;
}

void SuHighlighter::setViewportBlockRange(int firstBlock, int lastBlock)
{
    const int first = firstBlock < 0 ? -1 : firstBlock;
    const int last = lastBlock < first ? -1 : lastBlock;
    mViewportFirstBlock = first;
    mViewportLastBlock = last;
}

void SuHighlighter::clearViewportBlockRange()
{
    mViewportFirstBlock = -1;
    mViewportLastBlock = -1;
    invalidateViewportFormatCache();
}

bool SuHighlighter::hasViewportBlockRange() const
{
    return mViewportFirstBlock >= 0 && mViewportLastBlock >= mViewportFirstBlock;
}

bool SuHighlighter::formatsBlock(int blockNumber) const
{
    return !hasViewportBlockRange() || (blockNumber >= mViewportFirstBlock && blockNumber <= mViewportLastBlock);
}

void SuHighlighter::refreshVisibleBlocks()
{
    QTextDocument* target = document();
    if (!target || !hasViewportBlockRange())
    {
        return;
    }

    if (mViewportFirstBlock >= target->blockCount())
    {
        return;
    }
    if (mViewportFormattedBlocks.size() != target->blockCount())
    {
        mViewportFormattedBlocks.clear();
        mViewportFormattedBlocks.resize(target->blockCount());
        mViewportFormattedBlocks.fill(0);
    }
    QTextBlock block = target->findBlockByNumber(mViewportFirstBlock);
    const QTextBlock last = target->findBlockByNumber(qMin(mViewportLastBlock, target->blockCount() - 1));
    while (block.isValid())
    {
        // Folding can make the first and last visible blocks far apart in block numbers while
        // everything between them is hidden. Hidden blocks are not cached as formatted, so a
        // later unfold still formats them. Blocks already formatted for this theme/text are
        // skipped by the cache, leaving only newly exposed visible lines in the scroll path.
        const int number = block.blockNumber();
        if (mViewportFormattedBlocks.at(number) == 0 && block.isVisible())
        {
            rehighlightBlock(block);
            mViewportFormattedBlocks[number] = 1;
        }
        if (block == last)
        {
            break;
        }
        block = block.next();
    }
}

void SuHighlighter::highlightBlock(const QString& text)
{
    if (!formatsBlock(currentBlock().blockNumber()))
    {
        return;
    }

    const QColor color = mTheme.color(SuHighlightRole::Comment);
    if (!color.isValid())
    {
        return;
    }

    QTextCharFormat format;
    format.setForeground(color);
    for (int index = 0; index < text.size(); ++index)
    {
        const QChar character = text.at(index);
        if (character == QLatin1Char { ' ' } || character == QLatin1Char { '\t' } || character == QChar::Nbsp)
        {
            setFormat(index, 1, format);
        }
    }
}

void SuHighlighter::setTheme(const SuEditorTheme& theme)
{
    invalidateViewportFormatCache();
    mTheme = theme;
    rehighlight();
}

void SuHighlighter::setThemeWithoutRehighlight(const SuEditorTheme& theme)
{
    mTheme = theme;
    invalidateViewportFormatCache();
}

void SuHighlighter::invalidateViewportFormatCache()
{
    mViewportFormattedBlocks.clear();
}

SuTextHighlightSpans SuHighlighter::highlightPass()
{
    invalidateViewportFormatCache();
    mRoleSpans.clear();
    mRecordingRoleSpans = true;
    rehighlight();
    mRecordingRoleSpans = false;
    return mRoleSpans;
}

void SuHighlighter::setRoleFormat(int start, int length, SuHighlightRole role)
{
    setRoleFormat(start, length, role, false);
}

void SuHighlighter::setRoleFormat(int start, int length, SuHighlightRole role, bool bold)
{
    if (start < 0 || length <= 0)
    {
        return;
    }
    if (mRecordingRoleSpans)
    {
        // setRoleFormat() is called with block-relative offsets; the returned spans are document
        // offsets so the consumer does not have to know the block layout.
        const QTextBlock block = currentBlock();
        if (block.isValid())
        {
            mRoleSpans.append(SuTextHighlightSpan { static_cast<int>(block.position()) + start, length, role });
        }
    }
    QTextCharFormat format = mTheme.format(role);
    if (bold)
    {
        format.setFontWeight(QFont::Bold);
    }
    setFormat(start, length, format);
}

QT_END_NAMESPACE
