// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuLanguageService.h"
#include "SuLspTypes.h"

#include <QHash>
#include <QJsonObject>
#include <QJsonValue>
#include <QList>
#include <QProcessEnvironment>
#include <QString>
#include <QStringList>

QT_BEGIN_NAMESPACE

/**
 * @class SuLspSessionService
 * @brief The generic half of a language-server provider: sessions, document sync and requests.
 *
 * @details A provider subclasses this class and supplies only its policy: executable,
 * arguments/arguments environment, root discovery, language id, initialization options,
 * provider-specific notifications and code-action commands. Everything protocol-shaped lives
 * here: one process per session, handshake and timeout, reference-counted document store,
 * full-text synchronization with versions and a 120 ms debounce, request tokens and response
 * dispatch, diagnostics version gating, crash restart and shutdown order.
 *
 * The class is provider-neutral. It contains no executable name, settings key, root marker or
 * language name; those decisions are the subclass's hooks (see `SuLanguageService` for the
 * contract and the concrete provider subclasses for the policies).
 *
 * Diagnostics are published through the contract's diagnosticsPublished() signal. A provider
 * whose server reports diagnostics for files the editor has not opened can override
 * acceptsDiagnosticsForClosedPath(); the session then keeps those paths and clears them when it
 * stops instead of forgetting them at didClose.
 */
class GUSU_EXPORT SuLspSessionService : public SuLanguageService
{
    Q_OBJECT
public:
    explicit SuLspSessionService(QObject* parent = nullptr);
    ~SuLspSessionService() override;

    QString serviceName() const override;
    bool initialize(QString* error = nullptr) override;
    bool start(QString* error = nullptr) override;
    void stop() override;

    /**
     * @brief Restarts every running session with freshly reloaded provider settings.
     * @details Open documents stay open in the editors. The old server processes are shut
     * down, and each new process receives the documents' current text after its initialize
     * handshake. Providers reload their settings from startSession(), so a caller can change
     * the stored preferences and then call this method to apply them to live sessions.
     */
    void restartSessions();

    bool isAvailable() const override;
    QString statusText() const override;

    void ensureDocumentOpen(const QString& path, const QString& text, int version) override;
    void ensureDocumentOpenForContext(const QString& path,
                                      const QString& text,
                                      int version,
                                      const QString& contextPath) override;
    void didChange(const QString& path, const QString& text, int version) override;
    void didSave(const QString& path) override;
    void didClose(const QString& path) override;
    void filesChangedOnDisk(const QStringList& paths) override;

    quint64 requestHover(const QString& path, const SuTextPosition& position) override;
    quint64 requestDefinition(const QString& path, const SuTextPosition& position) override;
    quint64 requestDocumentSymbols(const QString& path) override;
    quint64 requestCompletion(const QString& path, const SuTextPosition& position) override;
    quint64 requestCompletionResolve(const QString& path, const SuCompletionItem& item) override;
    quint64 requestReferences(const QString& path, const SuTextPosition& position, bool includeDeclaration) override;
    quint64 requestDocumentHighlights(const QString& path, const SuTextPosition& position) override;
    quint64 requestRename(const QString& path, const SuTextPosition& position, const QString& newName) override;
    quint64 requestFormatting(const QString& path) override;
    quint64 requestRangeFormatting(const QString& path, const SuRange& range) override;
    quint64 requestCodeActions(const QString& path, const SuRange& range) override;
    quint64 requestTypeHierarchy(const QString& path, const SuTextPosition& position) override;
    quint64 requestSupertypes(const QString& contextPath, const SuTypeHierarchyItem& item) override;
    quint64 requestSubtypes(const QString& contextPath, const SuTypeHierarchyItem& item) override;

protected:
    /// A short provider id used in status text.
    virtual QString serverId() const = 0;

    /// The executable to start; empty means "not available" and disables requests.
    virtual QString serverExecutable() const = 0;

    /// The executable for one root. The default is serverExecutable(); a provider whose tool
    /// lives in the project's interpreter environment resolves it per root here.
    virtual QString serverExecutableForRoot(const SuLspRoot& root) const;

    /// The fixed arguments for @p root.
    virtual QStringList serverArguments(const SuLspRoot& root) const = 0;

    /// Extra environment variables for the server process (for example RUSTUP_TOOLCHAIN).
    virtual QProcessEnvironment serverEnvironment(const SuLspRoot& root) const;

    /**
     * @brief Loads provider settings before a session starts.
     * @details Called once from start() and again at the start of every session (including an
     * explicit restart), so a long-running service picks up changed preferences. A provider that
     * needs settings for serverExecutable() loads them here.
     */
    virtual bool prepare(QString* error = nullptr);

    /**
     * @brief Decides the session for @p path.
     * @param contextPath The document a navigation came from; a provider may reuse its session.
     * @param projects The current gusu projects as upper search boundaries.
     * @return false when no session can be chosen (no marker, no project root, ...).
     */
    virtual bool discoverRoot(const QString& path,
                              const QString& contextPath,
                              const QList<SuLspProject>& projects,
                              SuLspRoot* root) const = 0;

    /// The LSP languageId sent in didOpen for @p path.
    virtual QString languageIdForPath(const QString& path) const = 0;

    /// Lets a provider add capabilities, initializationOptions or workspace folders.
    virtual void extendInitializeParams(QJsonObject& params, const SuLspRoot& root) const;

    /// Answers one `workspace/configuration` section (for example `python` with `pythonPath`).
    /// The default is an empty object.
    virtual QJsonValue configurationForSection(const QString& section, const SuLspRoot& root) const;

    /**
     * @brief The companion document a query needs, or empty.
     * @details A C/C++ provider opens the header/source partner of @p path for one
     * references/rename query so the answer does not depend on its background index. An empty
     * string keeps the plain request path.
     */
    virtual QString queryCompanion(const QString& path) const;

    /// Translates a codeAction/textDocument/codeAction answer; providers may map commands.
    virtual QList<SuCodeAction> convertCodeActions(const QJsonValue& value) const;

    /// Whether diagnostics for a path that is not open in any editor are accepted.
    virtual bool acceptsDiagnosticsForClosedPath(const QString& path, const SuLspRoot& root) const;

    /**
     * @brief Whether changed files outside the editor must be reopened to refresh the index.
     * @details clangd ignores workspace/didChangeWatchedFiles (ClangdServer::onFileEvent is a
     * no-op), so a closed file's index shard stays stale until clangd parses that file again.
     * Providers that need this workaround opt in; a server with its own file watcher does not.
     */
    virtual bool refreshesClosedFilesOnDisk() const;

    /// Handles provider notifications; returns true when it consumed @p method.
    virtual bool handleNotificationExtra(const QString& method, const QJsonObject& params, QString* status);

    /// Handles provider server requests; returns true when it wrote a response.
    virtual bool handleServerRequestExtra(const QString& method, const QJsonObject& params, QJsonValue* result);

    /// The session key for @p root; default is root|auxiliary, both canonicalized.
    virtual QString sessionKeyFor(const SuLspRoot& root) const;

    /// Publishes status text through statusChanged().
    void setStatus(const QString& status);

private:
    enum class RequestKind
    {
        Hover,
        Definition,
        DocumentSymbols,
        Completion,
        CompletionResolve,
        References,
        DocumentHighlights,
        Rename,
        Formatting,
        CodeActions,
        TypeHierarchy,
        Supertypes,
        Subtypes,
        /// Internal: parse a companion document before a deferred references/rename request.
        Prewarm,
        /// Internal: parse one changed closed file so the server refreshes its index shard.
        Refresh
    };

    struct PendingRequest
    {
        quint64 serviceToken { 0 };
        QString path;
        RequestKind kind { RequestKind::Hover };
        /// A temporary document opened only for this request (a query companion or a refresh).
        QString temporaryDocument;
        /// For RequestKind::Prewarm: the query sent once the companion has parsed.
        RequestKind deferredKind { RequestKind::References };
        QString deferredPath;
        QString deferredMethod;
        QJsonObject deferredParams;
        /// The request as sent, so a ContentModified answer can be retried unchanged.
        QString method;
        QJsonObject params;
        int contentModifiedRetries { 0 };
    };

    struct Session;
    struct OpenDocument;

    void ensureDocumentOpenImpl(const QString& path, const QString& text, int version, const QString& contextPath);
    Session* sessionForDocument(const QString& path, const QString& contextPath = {});
    Session* createSession(const SuLspRoot& root);
    void startSession(Session* session);
    void sendInitialize(Session* session);
    void flushDocuments(Session* session);
    bool sendDidChange(Session* session, const QString& path, OpenDocument* document);
    void sendPendingChanges(Session* session);
    void clearSessionDiagnostics(Session* session);
    void stopSession(Session* session);
    void closeDocument(Session* session, const QString& path);
    quint64 sendRequest(Session* session,
                        RequestKind kind,
                        const QString& path,
                        const QString& method,
                        const QJsonObject& params,
                        const QString& temporaryDocument = {});
    QString openQueryCompanion(Session* session, const QString& path);
    quint64 sendRequestAfterPrewarm(Session* session,
                                    RequestKind kind,
                                    const QString& path,
                                    const QString& method,
                                    const QJsonObject& params,
                                    const QString& companion);
    void handleResponse(Session* session, quint64 token, const QJsonValue& result, const QJsonObject& error);
    void handleRequestResponse(Session* session,
                               quint64 token,
                               const PendingRequest& request,
                               const QJsonValue& result,
                               const QJsonObject& error);
    void rejectPending(Session* session, const QString& reason);
    void rejectPending(Session* session, const QString& path, const QString& reason);
    void handleRequestFailed(Session* session, quint64 token, const QString& reason);
    QJsonObject positionParams(const QString& path, const SuTextPosition& position) const;
    void handleNotification(Session* session, const QString& method, const QJsonObject& params);
    void handleServerRequest(Session* session, const QJsonValue& id, const QString& method, const QJsonObject& params);
    void handleInitializeTimeout(Session* session);
    void handleStartFailure(Session* session, const QString& reason);
    void handleProcessFinished(Session* session, int exitCode);
    void scheduleCrashRestart(Session* session);
    void refreshChangedClosedFiles(Session* session, const QStringList& paths);
    void flushWaitingRequests(Session* session);
    bool startRequestAfterPrewarm(Session* session,
                                  quint64 serviceToken,
                                  RequestKind kind,
                                  const QString& path,
                                  const QString& method,
                                  const QJsonObject& params,
                                  const QString& companion);
    QJsonObject initializeParams(const Session* session) const;
    void dispatchDiagnostics(Session* session, const QString& path, const QJsonObject& params);
    QList<SuLspProject> projectRoots() const;
    void refreshProjects();

    QString mStatus;
    QHash<QString, Session*> mSessions;
    QHash<QString, Session*> mPathSessions;
    QHash<QString, QString> mProjectRoots;
    quint64 mNextRequestToken { 1 };
    bool mProjectHooksConnected { false };
    bool mShuttingDown { false };
};

QT_END_NAMESPACE
