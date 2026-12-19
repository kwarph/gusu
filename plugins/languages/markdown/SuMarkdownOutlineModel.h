// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuMarkdownRenderer.h"
#include "SuOutlineModel.h"

#include <QString>

QT_BEGIN_NAMESPACE

/**
 * @class SuMarkdownOutlineModel
 * @brief The Markdown Outline rows: headings nested by level, from the shared md4c parse.
 *
 * @details The rows are built from SuMarkdownRenderer::Result::headings, i.e. the same md4c
 * parse that produced the preview HTML. Headings inside fenced code blocks are not Markdown
 * headings and are ignored; headings inside blockquotes/list items are included because md4c
 * reports them. Raw HTML `<hN>` headings are not Markdown heading blocks and are not included.
 * Each row's range covers its section up to the next heading of the same or a higher level, so
 * the Outline follows the caret in the section and a parent heading still owns the text before
 * its first child.
 */
class SuMarkdownOutlineModel : public SuOutlineModel
{
    Q_OBJECT
public:
    explicit SuMarkdownOutlineModel(QObject* parent = nullptr);

    /// Rebuilds the rows from @p text and its already parsed @p result.
    void rebuild(const QString& text, const SuMarkdownRenderer::Result& result);
};

QT_END_NAMESPACE
