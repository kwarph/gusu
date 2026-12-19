// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuCppSnapshotHighlighter.h"

#include "SuCppHighlighter.h"
#include "SuCppTreeSitter.h"
#include "SuDocumentSyntax.h"
#include "SuHighlighter.h"
#include "SuCppTreeSitterHighlighter.h"

#include <QTextDocument>

#include <memory>

QT_BEGIN_NAMESPACE

SuTextHighlightSpans suCppHighlightSnapshot(const QString& text)
{
    if (text.isEmpty())
    {
        return {};
    }

    QTextDocument document;
    document.setPlainText(text);

    // Declaration order makes the highlighter die before the session, which dies before the
    // document, exactly as SuDocumentSyntax requires.
    std::unique_ptr<SuDocumentSyntax> syntax = std::make_unique<SuDocumentSyntax>(&document, suCppTreeSitterLanguage());
    std::unique_ptr<SuHighlighter> highlighter;
    if (syntax->isAvailable())
    {
        auto candidate = std::make_unique<SuCppTreeSitterHighlighter>(&document, syntax.get());
        if (candidate->isAvailable())
        {
            highlighter = std::move(candidate);
        }
    }
    if (!highlighter)
    {
        highlighter = std::make_unique<SuCppHighlighter>(&document);
    }

    return highlighter->highlightPass();
}

QT_END_NAMESPACE
