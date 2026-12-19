// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuHighlighter.h"

#include <QVector>

QT_BEGIN_NAMESPACE

class QTextDocument;

/**
 * @class SuYamlHighlighter
 * @brief The lexical YAML fallback used when the tree-sitter session is size-capped.
 *
 * @details It covers the common block style: mapping keys (Field), plain and quoted scalars
 * (String), numbers, booleans/null (Builtin), comments, anchors/aliases (Variable), tags (Type)
 * and directives (Keyword). Block scalar bodies (`key: |` / `key: >`) are left unformatted:
 * writing to a pipe is data, not YAML structure, and coloring its lines as keys or numbers was
 * especially noisy in build logs. Flow collections are left to the tree-sitter engine. There is
 * no document-wide state pass at open: a block-scalar range prefix is built only as far as the
 * highest visible block needs it and reused across format-only repaints; an actual text edit
 * invalidates it. Scrolling in a large YAML file therefore never rescans the prefix for every
 * visible line. The viewport range from SuHighlighter keeps format ranges offscreen.
 */
class SuYamlHighlighter : public SuHighlighter
{
    Q_OBJECT
public:
    explicit SuYamlHighlighter(QTextDocument* document);
    ~SuYamlHighlighter() override;
    /// Call after an actual text edit. Formatting repaints must not clear the prefix cache.
    void invalidateBlockScalarCache();

protected:
    void highlightBlock(const QString& text) override;

private:
    void scanValue(const QString& text, int start, int end, bool formatRoles);
    void scanBlock(const QString& text, bool formatRoles);
    bool isBlockScalarContent(int blockNumber);
    void scanBlockScalarThrough(int lastBlock);
    QVector<quint8> mBlockScalarContent;
    int mBlockScalarScannedBlocks { 0 };
    int mBlockScalarActiveIndent { -1 };
};

QT_END_NAMESPACE
