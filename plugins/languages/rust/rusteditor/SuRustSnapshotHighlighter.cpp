// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuRustSnapshotHighlighter.h"

#include "SuDocumentSyntax.h"
#include "SuHighlighter.h"
#include "SuRustHighlighter.h"
#include "SuRustTreeSitter.h"
#include "SuRustTreeSitterHighlighter.h"
#include "SuTreeSitterHighlighter.h"

#include <QTextDocument>

#include <memory>

QT_BEGIN_NAMESPACE

SuTextHighlightSpans suRustHighlightSnapshot(const QString& text)
{
    if (text.isEmpty())
    {
        return {};
    }

    QTextDocument document;
    document.setPlainText(text);

    // Declaration order keeps the highlighter alive longer than the session and the session
    // longer than the document, which is what SuDocumentSyntax requires.
    std::unique_ptr<SuDocumentSyntax> syntax =
        std::make_unique<SuDocumentSyntax>(&document, suRustTreeSitterLanguage());
    std::unique_ptr<SuHighlighter> highlighter;
    if (syntax->isAvailable())
    {
        auto candidate = std::make_unique<SuRustTreeSitterHighlighter>(&document, syntax.get());
        if (candidate->isAvailable())
        {
            highlighter = std::move(candidate);
        }
    }
    if (!highlighter)
    {
        // Keep diff/History and the fold-preview tooltip colored for files above the cap or
        // when the grammar/query is unavailable.
        highlighter = std::make_unique<SuRustHighlighter>(&document);
    }
    return highlighter->highlightPass();
}

QT_END_NAMESPACE
