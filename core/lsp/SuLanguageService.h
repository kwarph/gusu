// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"
#include "SuLanguageTypes.h"
#include "SuService.h"

#include <QList>
#include <QObject>
#include <QString>
#include <QStringList>

QT_BEGIN_NAMESPACE

/**
 * @class SuLanguageService
 * @brief The language intelligence an editor consumes, independent of its provider.
 *
 * @details A provider answers language questions about an open document and publishes the
 * answers through signals; an editor never sees JSON, JSON-RPC or a server process. Language
 * plugins implement the contract under their language keys, and the contract itself names no
 * language and contains no provider-specific string.
 *
 * Documents are addressed by absolute path. The editor opens a document with its full text
 * and a monotonically increasing version, then reports every change with a new version.
 * Diagnostics carry the version they were computed for, so a consumer can drop an answer
 * that a later edit has made stale.
 *
 * The contract covers document synchronization and diagnostics, hover, definition,
 * document symbols, completion (including resolve), references (whose answer may contain
 * locations in other files), document highlights, rename, document/range formatting, code
 * actions and type hierarchy. A provider may ignore synchronization methods that do not apply
 * to it when it reports isAvailable() == false.
 */
class GUSU_EXPORT SuLanguageService : public QObject, public SuService
{
    Q_OBJECT
public:
    explicit SuLanguageService(QObject* parent = nullptr) :
        QObject { parent }
    {
    }
    ~SuLanguageService() override = default;

    /// Whether requests can be served; false when the backend executable is missing.
    virtual bool isAvailable() const = 0;

    /// A short human-readable state for a status bar, or an empty string when idle.
    virtual QString statusText() const = 0;

    /// Opens @p path with its full @p text at @p version. Calling it again for an open
    /// document updates the text without sending a separate change.
    virtual void ensureDocumentOpen(const QString& path, const QString& text, int version) = 0;

    /**
     * @brief Opens @p path in the language context of @p contextPath.
     *
     * @details An editor reached through navigation (Go to Definition, an include target)
     * passes the document the navigation came from. A provider that keeps one server session
     * per project can then parse the target with the source project's compile flags instead
     * of discovering a root for a header under a system directory. Providers without such a
     * context keep the default, which is exactly ensureDocumentOpen().
     */
    virtual void
    ensureDocumentOpenForContext(const QString& path, const QString& text, int version, const QString& contextPath)
    {
        Q_UNUSED(contextPath)
        ensureDocumentOpen(path, text, version);
    }

    /// Reports that @p path changed to @p text; @p version is monotonically increasing.
    virtual void didChange(const QString& path, const QString& text, int version) = 0;

    /// Reports that @p path was written to disk.
    virtual void didSave(const QString& path) = 0;

    /// Reports that @p path is no longer open in an editor.
    virtual void didClose(const QString& path) = 0;

    /**
     * @brief Reports files changed on disk outside the open-document text synchronization.
     * @details Search/Rename on closed files and other workspace operations write files without
     * an editor, so a provider that indexes closed files (for example clangd's background
     * index) must invalidate them explicitly. A provider without such an index may keep the
     * default no-op.
     */
    virtual void filesChangedOnDisk(const QStringList& paths)
    {
        Q_UNUSED(paths)
    }

    /// Requests the hover for @p position. Returns 0 when the request cannot be scheduled.
    virtual quint64 requestHover(const QString& path, const SuTextPosition& position) = 0;

    /// Requests the definitions for @p position. Returns 0 when the request cannot be scheduled.
    virtual quint64 requestDefinition(const QString& path, const SuTextPosition& position) = 0;

    /// Requests the document symbols for @p path. Returns 0 when the request cannot be scheduled.
    virtual quint64 requestDocumentSymbols(const QString& path) = 0;

    /// Requests completion at @p position. Returns 0 when the request cannot be scheduled.
    virtual quint64 requestCompletion(const QString& path, const SuTextPosition& position) = 0;

    /**
     * @brief Resolves @p item before the editor applies it.
     * @return A token, or 0 when the service does not resolve completion items.
     * @details Servers that defer `additionalTextEdits` (an auto-import `use`) or documentation
     *          answer them on `completionItem/resolve`. The editor calls this when the user
     *          accepts an item and applies the answer's edits together with the insertion. A
     *          zero return means "apply the item as-is"; the same applies when the request
     *          fails, so a completion is never lost to a resolve problem.
     */
    virtual quint64 requestCompletionResolve(const QString& path, const SuCompletionItem& item)
    {
        Q_UNUSED(path)
        Q_UNUSED(item)
        return 0;
    }

    /// Requests the references for @p position. Returns 0 when the request cannot be scheduled.
    /// @p includeDeclaration travels as the protocol's `context.includeDeclaration`; the
    /// declaration is then part of the answer instead of a separate call.
    virtual quint64 requestReferences(const QString& path, const SuTextPosition& position, bool includeDeclaration) = 0;

    /**
     * @brief Requests the occurrences of the symbol at @p position in @p path.
     * @return A token, or 0 when the service does not support document highlights or cannot
     *         schedule the request.
     * @details Unlike references, the answer is file-local and semantic: it is the
     *         `textDocument/documentHighlight` request, used by the editor's occurrence
     *         highlighting. A service without semantic support may leave the default.
     */
    virtual quint64 requestDocumentHighlights(const QString& path, const SuTextPosition& position)
    {
        Q_UNUSED(path)
        Q_UNUSED(position)
        return 0;
    }

    /// Requests a rename of the symbol at @p position to @p newName. The answer is a
    /// workspace edit that may touch files other than @p path.
    virtual quint64 requestRename(const QString& path, const SuTextPosition& position, const QString& newName) = 0;

    /// Requests formatting of the whole @p path.
    virtual quint64 requestFormatting(const QString& path) = 0;

    /// Requests formatting of @p range in @p path.
    virtual quint64 requestRangeFormatting(const QString& path, const SuRange& range) = 0;

    /// Requests quick fixes/refactors for @p range in @p path.
    virtual quint64 requestCodeActions(const QString& path, const SuRange& range) = 0;

    /**
     * @brief Resolves the type at @p position in @p path for the Type Hierarchy view.
     * @return A token, or 0 when the service cannot schedule the request.
     * @details The answer is the protocol's `textDocument/prepareTypeHierarchy`: one type
     *          hierarchy item, or an empty answer when the symbol is not a type. The default
     *          implementation returns 0, so a provider that does not support type hierarchy is
     *          left untouched.
     */
    virtual quint64 requestTypeHierarchy(const QString& path, const SuTextPosition& position)
    {
        Q_UNUSED(path)
        Q_UNUSED(position)
        return 0;
    }

    /// Requests the direct supertypes of @p item in the session of @p contextPath.
    virtual quint64 requestSupertypes(const QString& contextPath, const SuTypeHierarchyItem& item)
    {
        Q_UNUSED(contextPath)
        Q_UNUSED(item)
        return 0;
    }

    /// Requests the direct subtypes of @p item in the session of @p contextPath.
    virtual quint64 requestSubtypes(const QString& contextPath, const SuTypeHierarchyItem& item)
    {
        Q_UNUSED(contextPath)
        Q_UNUSED(item)
        return 0;
    }

signals:
    /**
     * @brief The complete diagnostic set for @p path.
     * @details An empty list with @c version == -1 means "clear": the document was closed,
     * the backend stopped, or an edit made the previous set stale. A non-negative version is
     * the document version the diagnostics were computed for.
     */
    void diagnosticsPublished(const QString& path, const QList<SuDiagnostic>& diagnostics, int version);

    /// The hover answer for @p token.
    void hoverReady(quint64 token, const SuHover& hover);

    /// The definition answer for @p token; empty when nothing was found.
    void definitionReady(quint64 token, const QList<SuLocation>& locations);

    /// The document-symbol answer for @p token; empty when the document has no symbols.
    void documentSymbolsReady(quint64 token, const QList<SuDocumentSymbol>& symbols);

    /// The completion answer for @p token; empty when there is nothing to suggest.
    void completionReady(quint64 token, const QList<SuCompletionItem>& items);

    /// The resolved completion item for @p token (additional edits and documentation filled in).
    void completionResolved(quint64 token, const SuCompletionItem& item);

    /// The references answer for @p token; empty when nothing was found. A reference may point
    /// at any file, including headers the editor never opened.
    void referencesReady(quint64 token, const QList<SuLocation>& locations);

    /// The file-local occurrence answer for @p token; empty when the symbol has no occurrences.
    void documentHighlightsReady(quint64 token, const QList<SuDocumentHighlight>& highlights);

    /// The rename answer for @p token; empty when there is nothing to change.
    void renameReady(quint64 token, const SuWorkspaceEdit& edit);

    /// The formatting answer for @p token; empty when the document is already formatted.
    void formattingReady(quint64 token, const QList<SuTextEdit>& edits);

    /// The code-action answer for @p token; empty when there is nothing to offer.
    void codeActionsReady(quint64 token, const QList<SuCodeAction>& actions);

    /// The type-hierarchy root for @p token; an empty item when the symbol is not a type.
    void typeHierarchyReady(quint64 token, const SuTypeHierarchyItem& item);

    /// The direct supertypes of one type item for @p token; empty when there are none.
    void supertypesReady(quint64 token, const QList<SuTypeHierarchyItem>& items);

    /// The direct subtypes of one type item for @p token; empty when there are none.
    void subtypesReady(quint64 token, const QList<SuTypeHierarchyItem>& items);

    /// A scheduled request cannot be answered. The token is released from then on.
    void requestFailed(quint64 token, const QString& reason);

    /// A server session finished its handshake; @p root is the directory it was started in.
    void sessionReady(const QString& root);

    /// The provider's state changed; suitable for a status bar.
    void statusChanged(const QString& status);
};

QT_END_NAMESPACE
