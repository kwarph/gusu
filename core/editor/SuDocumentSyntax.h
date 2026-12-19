// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuSyntaxTree.h"
#include "SuTreeSitterLanguage.h"

#include <QHash>
#include <QObject>
#include <QPointer>

QT_BEGIN_NAMESPACE

class QTextDocument;
struct TSQuery;

/**
 * @class SuDocumentSyntax
 * @brief The one tree-sitter tree of a document: single writer, generation counter, query handles.
 *
 * @details It owns the SuSyntaxTree, applies every QTextDocument edit to it and emits changed()
 * once the tree is current. Consumers — the highlighter, folding and Outline — only read. A reparse invalidates TSNodes, so consumers must either consume immediately or
 * store UTF-16 offsets together with generation().
 *
 * A session is created for one language and one document. A document whose UTF-8 text exceeds
 * language.sizeLimit gets an unavailable session and the caller keeps its lexical fallback.
 *
 * @par Lifetime
 * Destroy the session before the QTextDocument. QSyntaxHighlighter's destructor emits
 * contentsChange while detaching, and a session that outlives its document must not see that.
 * The session must also be created before the highlighter that consumes it, because Qt delivers
 * the document's contentsChange to receivers in connection order and the tree has to be current
 * before QSyntaxHighlighter's own pass.
 */
class GUSU_EXPORT SuDocumentSyntax : public QObject
{
    Q_OBJECT
public:
    SuDocumentSyntax(QTextDocument* document, SuTreeSitterLanguage language, QObject* parent = nullptr);
    ~SuDocumentSyntax() override;

    /// True when the grammar was accepted, the first parse succeeded and the text fits the cap.
    bool isAvailable() const;

    /// True when the document was rejected by the language's byte cap, not by a grammar/query
    /// failure. The editor uses this to choose the viewport-only lexical fallback.
    bool isSizeCapped() const;

    const SuTreeSitterLanguage& language() const;

    /// The tree, or nullptr when the language/parse is unavailable.
    const SuSyntaxTree* tree() const;

    /// Incremented after every applied edit; consumers use it to detect stale spans.
    quint64 generation() const;

    /**
     * @brief The compiled query for @p purpose.
     * @return nullptr when the language does not provide the query or it fails to compile.
     * @details The first session to ask compiles the query; later sessions of the same grammar,
     * purpose and query text share that TSQuery. Compiled queries live for the process lifetime,
     * so destroying one session never invalidates a query another session still uses.
     */
    TSQuery* query(const QString& purpose);

signals:
    /// Emitted after the tree has been updated for a document edit.
    void changed(quint64 generation);

private:
    void handleContentsChange(int position, int removed, int added);

    SuTreeSitterLanguage mLanguage;
    SuSyntaxTree mTree;
    QPointer<QTextDocument> mDocument;
    QHash<QString, TSQuery*> mQueries;
    quint64 mGeneration { 0 };
    bool mAvailable { false };
    bool mSizeCapped { false };
};

QT_END_NAMESPACE
