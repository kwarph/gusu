// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"
#include "SuTextTypes.h"

#include <QJsonObject>
#include <QJsonValue>
#include <QList>
#include <QMetaType>

QT_BEGIN_NAMESPACE

/**
 * @struct SuDiagnosticSeverity
 * @brief The four severities the Language Server Protocol defines.
 *
 * @details The numeric values match the protocol so conversion stays a cast; they are not
 * SuProblem severities. The Problems connector maps them to SuProblemSeverity.
 */
enum class SuDiagnosticSeverity
{
    Error = 1,
    Warning = 2,
    Information = 3,
    Hint = 4
};

/**
 * @struct SuDiagnostic
 * @brief One diagnostic published by a language service.
 *
 * @details Positions stay zero-based and ranges stay LSP-shaped; this is a transport-level
 * fact, not a Problems record. A consumer that wants to show it converts it to SuProblem
 * through SuLspProblems.
 */
struct SuDiagnostic
{
    SuRange range;
    SuDiagnosticSeverity severity { SuDiagnosticSeverity::Error };
    QString message;
    QString code;
    QString source;
};

/**
 * @struct SuLocation
 * @brief A navigable location answered by a definition or references request.
 *
 * @details The path is absolute and clean but not canonicalized, matching SuProblem and the
 * editor path. The range stays zero-based. Non-file URIs are dropped during conversion.
 */
struct SuLocation
{
    QString path;
    SuRange range;
};

/**
 * @enum SuDocumentHighlightKind
 * @brief The LSP document-highlight kind: plain text, read or write.
 *
 * @details The numeric values match the protocol so the conversion stays a cast. Read/write is
 * what lets the editor draw write occurrences differently from read occurrences.
 */
enum class SuDocumentHighlightKind
{
    Text = 1,
    Read = 2,
    Write = 3
};

/**
 * @struct SuDocumentHighlight
 * @brief One occurrence of the symbol at the requested position in the same document.
 *
 * @details A documentHighlight answer is file-local and semantic: comments, strings and
 * same-named symbols in other scopes are not included. Ranges stay zero-based, like every
 * language-service range.
 */
struct SuDocumentHighlight
{
    SuRange range;
    SuDocumentHighlightKind kind { SuDocumentHighlightKind::Text };
};

/**
 * @struct SuHover
 * @brief The documentation or signature shown for the symbol under the cursor.
 *
 * @details @c text is either markdown or plain text according to @c markdown. The range is the
 * range the server attributes the hover to; it is usually the symbol under the cursor.
 */
struct SuHover
{
    QString text;
    bool markdown { false };
    SuRange range;
};

/**
 * @struct SuCompletionItem
 * @brief One completion candidate, already reduced to the fields the local UI needs.
 *
 * @details @c insertText is the text to insert, with any server snippet already expanded to
 * plain text; @c filterText is the local prefix filtering key. @c cursorOffset is the caret
 * position inside @c insertText (the snippet's @c $0 / final tab stop), or -1 to leave the caret
 * after the inserted text. @c kind is the LSP CompletionItemKind (2 method, 3 function, ...).
 * @c payload is the server's original item: `completionItem/resolve` needs it back unchanged
 * (rust-analyzer keeps the auto-import request in `data`). @c additionalTextEdits are edits
 * that accompany the completion, such as the `use` statement of an auto-import.
 */
struct SuCompletionItem
{
    QString label;
    QString detail;
    QString insertText;
    QString filterText;
    int kind { 0 };
    int cursorOffset { -1 };
    QJsonObject payload;
    QList<SuTextEdit> additionalTextEdits;
};

/**
 * @struct SuDocumentSymbol
 * @brief One node of the document-symbol tree answered for the Outline.
 *
 * @details Children are ordered as the server sent them. An empty name with children is kept
 * (an anonymous namespace); an empty-name leaf is dropped during conversion.
 */
struct SuDocumentSymbol
{
    QString name;
    QString detail;
    int kind { 0 };
    SuRange range;
    SuRange selectionRange;
    QList<SuDocumentSymbol> children;
};

/**
 * @struct SuTypeHierarchyItem
 * @brief One type in a type hierarchy answer.
 *
 * @details This is the protocol's TypeHierarchyItem reduced to the data the view needs. @c kind
 * uses the LSP SymbolKind value (class, interface, struct, ...). @c data is the server's opaque
 * payload and must be sent back unchanged in a `typeHierarchy/supertypes` or
 * `typeHierarchy/subtypes` request; gusu never interprets it. @c range is the whole type
 * declaration and @c selectionRange is its name, used for navigation and highlighting.
 */
struct SuTypeHierarchyItem
{
    QString name;
    int kind { 0 };
    QString detail;
    QString path;
    SuRange range;
    SuRange selectionRange;
    QJsonValue data;
};

Q_DECLARE_METATYPE(SuDiagnostic)
Q_DECLARE_METATYPE(SuLocation)
Q_DECLARE_METATYPE(SuDocumentHighlight)
Q_DECLARE_METATYPE(QList<SuDocumentHighlight>)

/**
 * @struct SuFileEdit
 * @brief The edits one workspace operation applies to one file.
 *
 * @details A rename can touch several files (a header and its implementations). Ranges are
 * zero-based and UTF-16, like every language-service range; @c expected is filled by the
 * consumer before applying the edits when it has the current text.
 */
struct SuFileEdit
{
    QString path;
    QList<SuTextEdit> edits;
};

using SuWorkspaceEdit = QList<SuFileEdit>;

/**
 * @struct SuCodeAction
 * @brief One quick fix/refactor offered for a range.
 *
 * @details Actions with a workspace edit are shown by the editor. A provider whose server
 * encodes the edit inside a Command supplies a command handler to
 * SuLspConversions::codeActionsFromJson(); command-only actions without a mapping are ignored.
 * @c kind uses the LSP kind string (for example `quickfix`); @c preferred marks the server's
 * preferred action.
 */
struct SuCodeAction
{
    QString title;
    QString kind;
    bool preferred { false };
    SuWorkspaceEdit edit;
};
Q_DECLARE_METATYPE(SuHover)
Q_DECLARE_METATYPE(SuCompletionItem)
Q_DECLARE_METATYPE(SuDocumentSymbol)
Q_DECLARE_METATYPE(SuTypeHierarchyItem)
Q_DECLARE_METATYPE(SuFileEdit)
Q_DECLARE_METATYPE(SuWorkspaceEdit)
Q_DECLARE_METATYPE(SuCodeAction)
Q_DECLARE_METATYPE(QList<SuDiagnostic>)
Q_DECLARE_METATYPE(QList<SuLocation>)
Q_DECLARE_METATYPE(QList<SuCodeAction>)
Q_DECLARE_METATYPE(QList<SuCompletionItem>)
Q_DECLARE_METATYPE(QList<SuDocumentSymbol>)
Q_DECLARE_METATYPE(QList<SuTypeHierarchyItem>)

QT_END_NAMESPACE
