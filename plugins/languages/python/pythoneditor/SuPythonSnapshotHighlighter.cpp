// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuPythonSnapshotHighlighter.h"

#include "SuDocumentSyntax.h"
#include "SuHighlighter.h"
#include "SuPythonHighlighter.h"
#include "SuPythonTreeSitter.h"
#include "SuPythonTreeSitterHighlighter.h"
#include "SuTreeSitterHighlighter.h"

#include <QTextDocument>

#include <memory>

QT_BEGIN_NAMESPACE

SuTextHighlightSpans suPythonHighlightSnapshot(const QString& text)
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
        std::make_unique<SuDocumentSyntax>(&document, suPythonTreeSitterLanguage());
    std::unique_ptr<SuHighlighter> highlighter;
    if (syntax->isAvailable())
    {
        auto candidate = std::make_unique<SuPythonTreeSitterHighlighter>(&document, syntax.get());
        if (candidate->isAvailable())
        {
            highlighter = std::move(candidate);
        }
    }
    if (!highlighter)
    {
        // Keep diff/History and the fold-preview tooltip colored for files above the cap or
        // when the grammar/query is unavailable.
        highlighter = std::make_unique<SuPythonHighlighter>(&document);
    }
    return highlighter->highlightPass();
}

QT_END_NAMESPACE
