// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuHighlighter.h"

#include <QList>
#include <QPointer>
#include <QVector>

QT_BEGIN_NAMESPACE

class QTextDocument;
class SuDocumentSyntax;
class SuTreeSitterHighlighterPrivate;

/**
 * @class SuTreeSitterHighlighter
 * @brief The tree-sitter highlighter: query captures from a document syntax session as roles.
 *
 * @details The session owns and updates the tree; this class only reads it, converts the
 * captures into per-block UTF-16 spans and applies them through SuHighlighter. Capture names are
 * resolved to roles once per query capture id, so the per-parse loop does no string work.
 *
 * The session must outlive this object. Recreating the highlighter (a theme/engine reload) is
 * cheap: the session keeps the tree and the compiled query.
 */
class GUSU_EXPORT SuTreeSitterHighlighter : public SuHighlighter
{
    Q_OBJECT
public:
    SuTreeSitterHighlighter(QTextDocument* document, SuDocumentSyntax* syntax);
    ~SuTreeSitterHighlighter() override;

    bool isAvailable() const override;

    /// The language the session was created for, or an empty string when there is none.
    QString languageId() const;

protected:
    /**
     * @brief Lets the language re-color one capture by its node type and text.
     * @details Called for every capture only when the language sets
     * SuTreeSitterLanguage::refineCaptureRoles; @p role is the query's choice. The default keeps
     * it. CMake uses it to paint keyword arguments (PRIVATE, FILE_SET, HEADERS, ...) that a
     * predicate-free query cannot single out.
     */
    virtual SuHighlightRole refineCaptureRole(const QString& nodeType, const QString& text, SuHighlightRole role) const;

    void highlightBlock(const QString& text) override;

private:
    friend class SuTreeSitterHighlighterPrivate;

    SuTreeSitterHighlighterPrivate* impl;
};

QT_END_NAMESPACE
