// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// SuDocumentSyntax: single-writer tree, generation, query cache, byte cap and lifetime.

#include "SuDocumentSyntax.h"
#include "SuSyntaxTree.h"
#include "SuTreeSitterLanguage.h"

#include <tree_sitter/api.h>

#include <QApplication>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextStream>

struct TSLanguage;
extern "C" const TSLanguage* tree_sitter_cpp(void);

namespace
{
int failures = 0;

void check(bool condition, const QString& message)
{
    QTextStream stream { condition ? stdout : stderr };
    stream << (condition ? "ok: " : "FAIL: ") << message << '\n';
    if (!condition)
    {
        ++failures;
    }
}

SuTreeSitterLanguage cppLanguage(int sizeLimit = -1)
{
    SuTreeSitterLanguage language;
    language.id = QStringLiteral("cpp");
    language.grammarFn = &tree_sitter_cpp;
    language.queries.insert(QStringLiteral("highlights"), QByteArrayLiteral("(comment) @comment"));
    language.sizeLimit = sizeLimit;
    return language;
}
} // namespace

int main(int argc, char** argv)
{
    QApplication app { argc, argv };
    QCoreApplication::setApplicationName(QStringLiteral("gusu-document-syntax-test"));

    QTextDocument document;
    const QString source = QStringLiteral("// note\nint main() { return 0; }\n");
    document.setPlainText(source);
    document.adjustSize();

    int documentChanges = 0;
    QObject::connect(&document, &QTextDocument::contentsChange, [&documentChanges](int, int, int)
    {
        ++documentChanges;
    });

    SuDocumentSyntax syntax { &document, cppLanguage() };
    check(syntax.isAvailable(), QStringLiteral("the session is available for a small document"));
    check(syntax.tree() != nullptr, QStringLiteral("the session exposes its tree"));
    check(syntax.tree() && syntax.tree()->text() == source, QStringLiteral("the tree holds the document text"));
    check(syntax.generation() == 0, QStringLiteral("a fresh session starts at generation 0"));
    check(syntax.language().id == QStringLiteral("cpp"), QStringLiteral("the session keeps its language data"));

    TSQuery* highlights = syntax.query(QStringLiteral("highlights"));
    check(highlights != nullptr, QStringLiteral("the query compiles"));
    check(syntax.query(QStringLiteral("highlights")) == highlights, QStringLiteral("the query is cached"));

    TSQuery* sharedHighlights = nullptr;
    {
        QTextDocument secondDocument;
        secondDocument.setPlainText(QStringLiteral("// second\n"));
        SuDocumentSyntax secondSyntax { &secondDocument, cppLanguage() };
        sharedHighlights = secondSyntax.query(QStringLiteral("highlights"));
        check(sharedHighlights == highlights,
              QStringLiteral("sessions of the same language share the compiled query"));
    }
    check(sharedHighlights && ts_query_capture_count(sharedHighlights) == 1,
          QStringLiteral("destroying one session keeps the shared query valid"));

    QTextCursor cursor { &document };
    cursor.movePosition(QTextCursor::End);
    cursor.insertText(QStringLiteral("int added = 1;\n"));
    check(documentChanges > 0, QStringLiteral("contentsChange fires for the edit"));
    check(syntax.generation() == 1, QStringLiteral("an edit advances the generation"));
    check(syntax.tree() && syntax.tree()->text() == document.toPlainText(),
          QStringLiteral("the tree follows the document text"));

    const quint64 beforeReplacement = syntax.generation();
    document.setPlainText(QStringLiteral("struct Replaced {};\n"));
    check(syntax.generation() > beforeReplacement, QStringLiteral("a full replacement advances the generation"));
    check(syntax.tree() && syntax.tree()->text() == document.toPlainText(),
          QStringLiteral("a full replacement is applied to the tree"));

    SuTreeSitterLanguage capped = cppLanguage(8);
    QTextDocument largeDocument;
    largeDocument.setPlainText(QStringLiteral("int main() { return 0; }\n"));
    SuDocumentSyntax largeSyntax { &largeDocument, capped };
    check(!largeSyntax.isAvailable(), QStringLiteral("a document over the byte cap has no session"));
    check(largeSyntax.tree() == nullptr, QStringLiteral("an unavailable session exposes no tree"));
    check(largeSyntax.query(QStringLiteral("highlights")) == nullptr,
          QStringLiteral("an unavailable session compiles no query"));

    // The default cap is the editor's 128 KiB: just under it still gets a tree, just over it
    // does not. The boundary is what keeps the interactive latency bounded.
    {
        QString nearCapText;
        while (nearCapText.size() < SuSyntaxTreeDefaultSizeLimit - 512)
        {
            nearCapText += QStringLiteral("int value = 0;\n");
        }

        QTextDocument underDocument;
        underDocument.setPlainText(nearCapText);
        SuDocumentSyntax underSyntax { &underDocument, cppLanguage(SuSyntaxTreeDefaultSizeLimit) };
        check(underSyntax.isAvailable(), QStringLiteral("a document just under the default cap has a session"));

        QTextDocument overDocument;
        overDocument.setPlainText(nearCapText + QString(1024, QLatin1Char { ' ' }));
        SuDocumentSyntax overSyntax { &overDocument, cppLanguage(SuSyntaxTreeDefaultSizeLimit) };
        check(!overSyntax.isAvailable(), QStringLiteral("a document just over the default cap has no session"));
    }

    SuTreeSitterLanguage incomplete;
    QTextDocument otherDocument;
    SuDocumentSyntax incompleteSyntax { &otherDocument, incomplete };
    check(!incompleteSyntax.isAvailable(), QStringLiteral("an incomplete language descriptor is rejected"));

    // Production teardown order: the session must go before the document, because the
    // highlighter attached to the document emits contentsChange while it detaches.
    {
        QTextDocument scopedDocument;
        scopedDocument.setPlainText(QStringLiteral("int scoped = 1;\n"));
        auto* scopedSyntax = new SuDocumentSyntax { &scopedDocument, cppLanguage() };
        check(scopedSyntax->isAvailable(), QStringLiteral("the scoped session is available"));
        delete scopedSyntax;
    }

    return failures == 0 ? 0 : 1;
}
