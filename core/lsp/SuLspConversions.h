// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"
#include "SuLanguageTypes.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QJsonValue>

#include <functional>
#include <QList>
#include <QString>

QT_BEGIN_NAMESPACE

class QTextDocument;

/**
 * @class SuLspConversions
 * @brief Conversions between the protocol's JSON shapes, file URIs and gusu types.
 *
 * @details The class contains no provider-specific logic: it converts positions, ranges,
 * file URIs, diagnostics and the language request results. Paths stay absolute and clean and are
 * not canonicalized, so a diagnostic's path compares equal to the editor's path even when
 * the project uses symlinks.
 */
class GUSU_EXPORT SuLspConversions
{
public:
    /// A file:// URI for @p path, fully percent-encoded.
    static QString pathToUri(const QString& path);

    /// The local path in @p uri, or an empty string for a non-file URI.
    static QString uriToPath(const QString& uri);

    static SuTextPosition positionFromJson(const QJsonObject& json);
    static SuRange rangeFromJson(const QJsonObject& json);

    /// Converts a QTextDocument character offset to a zero-based line and UTF-16 column.
    static SuTextPosition textPosition(const QTextDocument* document, int characterOffset);

    static QJsonObject positionToJson(const SuTextPosition& position);
    static QJsonObject rangeToJson(const SuRange& range);

    /// Reads an LSP diagnostic array. Missing or unknown severities become Information.
    static QList<SuDiagnostic> diagnosticsFromJson(const QJsonArray& array);

    /// Reads a definition/references result: Location, LocationLink, an array of either, or null.
    static QList<SuLocation> locationsFromJson(const QJsonValue& value);

    /// Reads a textDocument/documentHighlight result: an array of {range, kind?}.
    static QList<SuDocumentHighlight> documentHighlightsFromJson(const QJsonValue& value);

    /// Reads an LSP TextEdit array (formatting and documentChanges entries).
    static QList<SuTextEdit> textEditsFromJson(const QJsonValue& value);

    /// Reads an LSP WorkspaceEdit from either `changes` or `documentChanges`.
    static SuWorkspaceEdit workspaceEditFromJson(const QJsonValue& value);

    /// Reads a code-action result; a provider-supplied command handler may fold a Command into its edit.
    /**
     * @brief Converts a textDocument/codeAction answer.
     * @param commandHandler Optional provider mapping from a Command name and arguments to the
     *        workspace edit it would apply. Some servers put the edit inside a Command instead of
     *        in the CodeAction's `edit` field; the mapping itself is provider policy and stays
     *        out of this class.
     */
    using CodeActionCommandHandler = std::function<SuWorkspaceEdit(const QString& command, const QJsonArray& arguments)>;
    static QList<SuCodeAction> codeActionsFromJson(const QJsonValue& value,
                                                   const CodeActionCommandHandler& commandHandler = {});

    /// Converts one diagnostic back into the protocol shape used by code-action context.
    static QJsonObject diagnosticToJson(const SuDiagnostic& diagnostic);

    /// Reads a hover result; its contents may be a string, MarkupContent, MarkedString or array.
    static SuHover hoverFromJson(const QJsonValue& value);

    /// Reads a CompletionList or a bare completion item array.
    static QList<SuCompletionItem> completionItemsFromJson(const QJsonValue& value);

    /// Reads one completion item, e.g. the answer of completionItem/resolve.
    static SuCompletionItem completionItemFromJson(const QJsonValue& value);

    /// Reads hierarchical DocumentSymbol or flat SymbolInformation results.
    static QList<SuDocumentSymbol> documentSymbolsFromJson(const QJsonValue& value);

    /// Reads one `TypeHierarchyItem`; an empty name means the value was not a usable item.
    static SuTypeHierarchyItem typeHierarchyItemFromJson(const QJsonObject& json);

    /// Reads a prepareTypeHierarchy answer (one item, an array, or null).
    static QList<SuTypeHierarchyItem> typeHierarchyItemsFromJson(const QJsonValue& value);

    /// Encodes one type item for a `typeHierarchy/supertypes` or `typeHierarchy/subtypes` request.
    static QJsonObject typeHierarchyItemToJson(const SuTypeHierarchyItem& item);

    /// The numeric LSP severity for a diagnostic severity.
    static int severityToJson(SuDiagnosticSeverity severity);
};

QT_END_NAMESPACE
