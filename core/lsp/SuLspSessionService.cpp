// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuLspSessionService.h"

#include "SuEditorSettings.h"
#include "SuLspClient.h"
#include "SuLspConversions.h"
#include "SuProject.h"
#include "SuProjectManager.h"
#include "SuServices.h"
#include "SuTextEncoding.h"
#include "SuVersion.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QSet>
#include <QTimer>
#include <QUrl>

#include <utility>

QT_BEGIN_NAMESPACE

namespace
{
constexpr int InitializeTimeoutMs { 10000 };
constexpr int ChangeDebounceMs { 120 };
constexpr int RestartDelayMs { 1500 };
constexpr int RepeatCrashWindowMs { 60000 };
constexpr int ShutdownRequestWaitMs { 800 };
constexpr int ExitWaitMs { 300 };
/// LSP ContentModified (-32801): the server has not caught up with the client's edits yet.
/// The specification asks the client to retry instead of reporting a failed request.
constexpr int ContentModifiedErrorCode { -32801 };
constexpr int MaximumContentModifiedRetries { 5 };

QString normalizedPath(const QString& path)
{
    if (path.isEmpty())
    {
        return {};
    }

    return QDir::cleanPath(QFileInfo { path }.absoluteFilePath());
}

QString canonicalOrAbsolute(const QString& path)
{
    if (path.isEmpty())
    {
        return {};
    }

    const QString canonical = QFileInfo { path }.canonicalFilePath();
    return canonical.isEmpty() ? normalizedPath(path) : QDir::cleanPath(canonical);
}

bool isUnder(const QString& path, const QString& directory)
{
    if (path.isEmpty() || directory.isEmpty())
    {
        return false;
    }

    if (path == directory)
    {
        return true;
    }

    if (directory == QStringLiteral("/"))
    {
        return path.startsWith(QLatin1Char { '/' });
    }

    return path.startsWith(directory + QLatin1Char { '/' });
}

bool positionBefore(const SuTextPosition& left, const SuTextPosition& right)
{
    return left.line < right.line || (left.line == right.line && left.character < right.character);
}

bool rangesOverlap(const SuRange& left, const SuRange& right)
{
    return !positionBefore(left.end, right.start) && !positionBefore(right.end, left.start);
}

QJsonObject formattingOptions()
{
    const SuEditorSettings settings = SuEditorSettings::load();
    QJsonObject options;
    options.insert(QStringLiteral("tabSize"), settings.tabWidth);
    options.insert(QStringLiteral("insertSpaces"), settings.insertSpaces);
    return options;
}

QString errorMessage(const QJsonObject& error)
{
    const QString message = error.value(QStringLiteral("message")).toString();
    return message.isEmpty() ? QStringLiteral("The language server reported an error.") : message;
}

/// Reads a companion file for the temporary didOpen. The same 2 MiB cap as document sync keeps
/// a huge file from being sent just to make one rename complete.
bool readCompanionText(const QString& path, QString* text)
{
    constexpr qint64 MaximumCompanionBytes { 2LL * 1024 * 1024 };

    QFile file { path };
    if (!file.open(QIODevice::ReadOnly) || file.size() > MaximumCompanionBytes)
    {
        return false;
    }

    const SuTextEncoding::Decoded decoded =
        SuTextEncoding::decode(file.readAll(), SuTextEncoding::defaultForPath(path), false);
    if (!decoded.ok)
    {
        return false;
    }
    *text = decoded.text;
    return true;
}
} // namespace

struct SuLspSessionService::OpenDocument
{
    int references { 0 };
    int version { 0 };
    int lastSentVersion { 0 };
    bool opened { false };
    bool pendingChange { false };
    /// Opened only to make the server reparse a closed file; diagnostics are not published.
    bool refreshOnly { false };
    QString text;
    QList<SuDiagnostic> diagnostics;
};

struct SuLspSessionService::Session : QObject
{
    explicit Session(QObject* parent = nullptr) :
        QObject { parent }
    {
    }

    ~Session() override
    {
        for (OpenDocument* document : std::as_const(documents))
        {
            delete document;
        }
    }

    SuLspRoot rootInfo;
    QSet<QString> diagnosticPaths;
    SuLspClient* client { nullptr };
    QTimer* initializeTimer { nullptr };
    QTimer* changeTimer { nullptr };
    QTimer* restartTimer { nullptr };
    QHash<QString, OpenDocument*> documents;
    QHash<quint64, PendingRequest> pending;
    QList<PendingRequest> waiting;
    QSet<QString> refreshingPaths;
    QJsonObject serverCapabilities;
    quint64 initializeToken { 0 };
    QString stderrTail;
    qint64 lastCrashMs { 0 };
    bool initialized { false };
    bool stopping { false };
    bool failedPermanently { false };
    bool crashedBefore { false };
    bool autoRestartBlocked { false };
};

SuLspSessionService::SuLspSessionService(QObject* parent) :
    SuLanguageService { parent }
{
}

SuLspSessionService::~SuLspSessionService()
{
    stop();
}

QString SuLspSessionService::serviceName() const
{
    return serverId();
}

bool SuLspSessionService::initialize(QString* error)
{
    Q_UNUSED(error)
    return true;
}

bool SuLspSessionService::start(QString* error)
{
    Q_UNUSED(error)

    if (!prepare(error))
    {
        return false;
    }

    if (!mProjectHooksConnected)
    {
        QObject::connect(projectManager, &SuProjectManager::projectAdded, this, [this](const QString&)
        {
            refreshProjects();
        });
        QObject::connect(projectManager, &SuProjectManager::projectOpened, this, [this](const QString&)
        {
            refreshProjects();
        });
        QObject::connect(projectManager, &SuProjectManager::projectClosed, this, [this](const QString&)
        {
            refreshProjects();
        });
        QObject::connect(projectManager, &SuProjectManager::projectRelocated, this,
                         [this](const QString&, const QString&)
        {
            refreshProjects();
        });
        QObject::connect(projectManager, &SuProjectManager::projectRemoved, this, [this](const QString& name)
        {
            const QString location = mProjectRoots.value(name);
            const QList<Session*> sessions = mSessions.values();
            for (Session* session : sessions)
            {
                if (session->rootInfo.projectName == name || (!location.isEmpty() && isUnder(session->rootInfo.root, location)))
                {
                    stopSession(session);
                }
            }
            refreshProjects();
        });
        mProjectHooksConnected = true;
    }

    refreshProjects();
    return true;
}

void SuLspSessionService::stop()
{
    mShuttingDown = true;

    const QList<Session*> sessions = mSessions.values();
    for (Session* session : sessions)
    {
        stopSession(session);
    }

    mSessions.clear();
    mPathSessions.clear();
    setStatus({});
    mShuttingDown = false;
}

void SuLspSessionService::restartSessions()
{
    if (mShuttingDown)
    {
        return;
    }

    const QList<Session*> sessions = mSessions.values();
    for (Session* session : sessions)
    {
        if (!session || session->stopping)
        {
            continue;
        }

        session->initializeTimer->stop();
        session->changeTimer->stop();
        session->restartTimer->stop();

        const bool wasInitialized = session->initialized;
        session->initialized = false;
        session->initializeToken = 0;
        session->serverCapabilities = {};
        session->failedPermanently = false;
        session->autoRestartBlocked = false;
        session->crashedBefore = false;
        session->lastCrashMs = 0;

        rejectPending(session, tr("The language server is restarting."));

        if (SuLspClient* client = session->client)
        {
            session->client = nullptr;
            if (client->isRunning())
            {
                if (wasInitialized)
                {
                    client->sendRequest(QStringLiteral("shutdown"), {});
                    if (!client->waitForFinished(ShutdownRequestWaitMs))
                    {
                        client->sendNotification(QStringLiteral("exit"), {});
                        if (!client->waitForFinished(ExitWaitMs))
                        {
                            client->kill();
                            client->waitForFinished(ExitWaitMs);
                        }
                    }
                }
                else
                {
                    client->kill();
                    client->waitForFinished(ExitWaitMs);
                }
            }
            client->deleteLater();
        }

        clearSessionDiagnostics(session);
        startSession(session);
    }
}

bool SuLspSessionService::isAvailable() const
{
    return !serverExecutable().isEmpty();
}

QString SuLspSessionService::serverExecutableForRoot(const SuLspRoot& root) const
{
    Q_UNUSED(root)
    return serverExecutable();
}

QString SuLspSessionService::statusText() const
{
    return mStatus;
}

void SuLspSessionService::ensureDocumentOpen(const QString& path, const QString& text, int version)
{
    ensureDocumentOpenImpl(path, text, version, {});
}

void SuLspSessionService::ensureDocumentOpenForContext(const QString& path,
                                                   const QString& text,
                                                   int version,
                                                   const QString& contextPath)
{
    ensureDocumentOpenImpl(path, text, version, contextPath);
}

void SuLspSessionService::ensureDocumentOpenImpl(const QString& path,
                                             const QString& text,
                                             int version,
                                             const QString& contextPath)
{
    if (path.isEmpty())
    {
        return;
    }

    Session* session = sessionForDocument(path, contextPath);
    if (!session)
    {
        return;
    }

    OpenDocument* document = session->documents.value(path);
    bool changed = false;
    if (!document)
    {
        document = new OpenDocument;
        document->references = 1;
        session->documents.insert(path, document);
    }
    else
    {
        ++document->references;
        changed = document->text != text;
        document->refreshOnly = false;
    }

    document->text = text;
    document->version = qMax(0, version);

    if (session->initialized && session->client)
    {
        if (document->opened)
        {
            if (changed)
            {
                document->pendingChange = true;
                session->changeTimer->start();
            }
        }
        else
        {
            flushDocuments(session);
        }
        return;
    }

    if (!session->client && !session->failedPermanently)
    {
        startSession(session);
    }
}

void SuLspSessionService::didChange(const QString& path, const QString& text, int version)
{
    if (path.isEmpty())
    {
        return;
    }

    Session* session = mPathSessions.value(path);
    if (!session)
    {
        session = sessionForDocument(path);
    }
    if (!session)
    {
        return;
    }

    OpenDocument* document = session->documents.value(path);
    if (!document)
    {
        document = new OpenDocument;
        document->references = 1;
        session->documents.insert(path, document);
    }
    else
    {
        document->refreshOnly = false;
    }

    document->text = text;
    document->version = qMax(version, document->version);
    document->pendingChange = true;
    document->diagnostics.clear();
    session->diagnosticPaths.remove(path);

    if (session->initialized && session->client)
    {
        session->changeTimer->start();
    }
    else if (!session->client && !session->failedPermanently)
    {
        startSession(session);
    }
}

void SuLspSessionService::didSave(const QString& path)
{
    Session* session = mPathSessions.value(path);
    if (!session || !session->initialized || !session->client)
    {
        return;
    }

    OpenDocument* document = session->documents.value(path);
    if (!document || !document->opened)
    {
        return;
    }

    QJsonObject textDocument;
    textDocument.insert(QStringLiteral("uri"), SuLspConversions::pathToUri(path));

    QJsonObject params;
    params.insert(QStringLiteral("textDocument"), textDocument);
    session->client->sendNotification(QStringLiteral("textDocument/didSave"), params);
}

void SuLspSessionService::didClose(const QString& path)
{
    Session* session = mPathSessions.value(path);
    if (!session)
    {
        return;
    }

    closeDocument(session, path);
    mPathSessions.remove(path);
}

void SuLspSessionService::filesChangedOnDisk(const QStringList& paths)
{
    if (paths.isEmpty())
    {
        return;
    }

    QStringList changed;
    for (const QString& path : paths)
    {
        const QString canonical = canonicalOrAbsolute(path);
        if (!canonical.isEmpty() && !changed.contains(canonical))
        {
            changed.append(canonical);
        }
    }
    if (changed.isEmpty())
    {
        return;
    }

    for (Session* session : std::as_const(mSessions))
    {
        if (!session || !session->initialized || !session->client)
        {
            continue;
        }

        const QString root = canonicalOrAbsolute(session->rootInfo.root);
        QJsonArray changes;
        for (const QString& path : std::as_const(changed))
        {
            if (!root.isEmpty() && !isUnder(path, root))
            {
                continue;
            }
            QJsonObject change;
            change.insert(QStringLiteral("uri"), SuLspConversions::pathToUri(path));
            change.insert(QStringLiteral("type"), 2); // Changed
            changes.append(change);
        }
        if (changes.isEmpty())
        {
            continue;
        }

        QJsonObject params;
        params.insert(QStringLiteral("changes"), changes);
        session->client->sendNotification(QStringLiteral("workspace/didChangeWatchedFiles"), params);

        refreshChangedClosedFiles(session, changed);
    }
}

bool SuLspSessionService::refreshesClosedFilesOnDisk() const
{
    return false;
}

void SuLspSessionService::refreshChangedClosedFiles(Session* session, const QStringList& paths)
{
    if (!session || !session->initialized || !session->client || !refreshesClosedFilesOnDisk())
    {
        return;
    }

    const QString root = canonicalOrAbsolute(session->rootInfo.root);
    for (const QString& path : paths)
    {
        if ((!root.isEmpty() && !isUnder(path, root)) || session->refreshingPaths.contains(path))
        {
            continue;
        }

        bool alreadyOpen = false;
        for (auto it = session->documents.constBegin(); it != session->documents.constEnd(); ++it)
        {
            if (canonicalOrAbsolute(it.key()) == path)
            {
                alreadyOpen = true;
                break;
            }
        }
        if (alreadyOpen)
        {
            continue;
        }

        QString text;
        if (!readCompanionText(path, &text))
        {
            continue;
        }

        auto* document = new OpenDocument;
        document->references = 1;
        document->text = text;
        document->version = 1;
        document->refreshOnly = true;
        session->documents.insert(path, document);
        flushDocuments(session);

        QJsonObject textDocument;
        textDocument.insert(QStringLiteral("uri"), SuLspConversions::pathToUri(path));
        QJsonObject params;
        params.insert(QStringLiteral("textDocument"), textDocument);
        const quint64 serviceToken = sendRequest(session, RequestKind::Refresh, path,
                                                 QStringLiteral("textDocument/documentSymbol"), params, path);
        if (serviceToken == 0)
        {
            closeDocument(session, path);
            continue;
        }
        session->refreshingPaths.insert(path);
    }
}

void SuLspSessionService::flushWaitingRequests(Session* session)
{
    if (!session || !session->initialized || !session->client || !session->refreshingPaths.isEmpty()
        || session->waiting.isEmpty())
    {
        return;
    }

    const QList<PendingRequest> waiting = session->waiting;
    session->waiting.clear();
    for (const PendingRequest& request : waiting)
    {
        if (!session->initialized || !session->client)
        {
            emit requestFailed(request.serviceToken, tr("The language server is not available."));
            continue;
        }

        const QString companion = openQueryCompanion(session, request.path);
        if (!startRequestAfterPrewarm(session, request.serviceToken, request.kind, request.path,
                                      request.method, request.params, companion))
        {
            emit requestFailed(request.serviceToken, tr("The language server is not available."));
        }
    }
}

/// The session-local half of didClose(). A temporary companion opened for one query has no
/// mPathSessions entry, so it is closed through this method instead of the public didClose().
void SuLspSessionService::closeDocument(Session* session, const QString& path)
{
    if (!session)
    {
        return;
    }

    OpenDocument* document = session->documents.value(path);
    if (!document)
    {
        return;
    }

    if (document->references > 1)
    {
        --document->references;
        return;
    }

    if (document->opened && session->initialized && session->client)
    {
        QJsonObject textDocument;
        textDocument.insert(QStringLiteral("uri"), SuLspConversions::pathToUri(path));

        QJsonObject params;
        params.insert(QStringLiteral("textDocument"), textDocument);
        session->client->sendNotification(QStringLiteral("textDocument/didClose"), params);
    }

    rejectPending(session, path, tr("The document was closed."));
    // A provider that keeps diagnostics for closed files (for example a workspace check)
    // leaves the published records alone; the session stop clears them.
    if (!document->refreshOnly && !acceptsDiagnosticsForClosedPath(path, session->rootInfo))
    {
        emit diagnosticsPublished(path, {}, -1);
        session->diagnosticPaths.remove(path);
    }

    delete document;
    session->documents.remove(path);

    if (session->documents.isEmpty())
    {
        stopSession(session);
    }
}

QString SuLspSessionService::openQueryCompanion(Session* session, const QString& path)
{
    if (!session || !session->initialized || !session->client || path.isEmpty())
    {
        return {};
    }

    const QString companion = queryCompanion(path);
    if (companion.isEmpty())
    {
        return {};
    }

    // An open editor (or a concurrent query) already owns the document: its text is
    // authoritative and the query must not replace it with the disk version.
    for (auto it = session->documents.constBegin(); it != session->documents.constEnd(); ++it)
    {
        if (canonicalOrAbsolute(it.key()) == canonicalOrAbsolute(companion))
        {
            return {};
        }
    }

    QString text;
    if (!readCompanionText(companion, &text))
    {
        return {};
    }

    auto* document = new OpenDocument;
    document->references = 1;
    document->text = text;
    document->version = 1;
    session->documents.insert(companion, document);
    flushDocuments(session);
    return companion;
}

SuLspSessionService::Session* SuLspSessionService::sessionForDocument(const QString& path, const QString& contextPath)
{
    if (Session* existing = mPathSessions.value(path))
    {
        return existing;
    }

    // A document opened from another document's navigation shares that document's session, so
    // a system header is parsed with the source project's include paths and compile flags.
    // Without this, the provider would discover a root at the header's own directory and
    // report hundreds of "file not found" diagnostics for every project include.
    if (!contextPath.isEmpty())
    {
        Session* context = mPathSessions.value(contextPath);
        if (!context)
        {
            context = mPathSessions.value(normalizedPath(contextPath));
        }
        if (context)
        {
            mPathSessions.insert(path, context);
            return context;
        }
    }

    SuLspRoot root;
    if (!discoverRoot(normalizedPath(path), contextPath, projectRoots(), &root))
    {
        return nullptr;
    }

    Session* session = createSession(root);
    if (session)
    {
        mPathSessions.insert(path, session);
    }
    return session;
}

SuLspSessionService::Session* SuLspSessionService::createSession(const SuLspRoot& root)
{
    SuLspRoot normalized;
    normalized.root = normalizedPath(root.root);
    normalized.auxiliary = normalizedPath(root.auxiliary);
    normalized.projectName = root.projectName;

    const QString key = sessionKeyFor(normalized);
    if (Session* existing = mSessions.value(key))
    {
        return existing;
    }

    auto* session = new Session { this };
    session->rootInfo = normalized;

    session->initializeTimer = new QTimer { session };
    session->initializeTimer->setSingleShot(true);
    session->initializeTimer->setInterval(InitializeTimeoutMs);
    QObject::connect(session->initializeTimer, &QTimer::timeout, this, [this, session]()
    {
        handleInitializeTimeout(session);
    });

    session->changeTimer = new QTimer { session };
    session->changeTimer->setSingleShot(true);
    session->changeTimer->setInterval(ChangeDebounceMs);
    QObject::connect(session->changeTimer, &QTimer::timeout, this, [this, session]()
    {
        sendPendingChanges(session);
    });

    session->restartTimer = new QTimer { session };
    session->restartTimer->setSingleShot(true);
    session->restartTimer->setInterval(RestartDelayMs);
    QObject::connect(session->restartTimer, &QTimer::timeout, this, [this, session]()
    {
        startSession(session);
    });

    mSessions.insert(key, session);
    return session;
}

void SuLspSessionService::startSession(Session* session)
{
    if (!session || session->stopping || mShuttingDown)
    {
        return;
    }

    if (session->client)
    {
        if (session->client->isRunning())
        {
            return;
        }

        rejectPending(session, tr("The language server stopped."));
        session->client->deleteLater();
        session->client = nullptr;
    }

    // A session can outlive the service start that first read the provider settings. Reload
    // them here so a new session (or an explicit restart) uses the current preference values.
    if (!prepare(nullptr))
    {
        session->failedPermanently = true;
        setStatus(tr("%1: settings unavailable").arg(serverId()));
        return;
    }

    const QString executable = serverExecutableForRoot(session->rootInfo);
    if (executable.isEmpty())
    {
        session->failedPermanently = true;
        setStatus(tr("%1: executable not found").arg(serverId()));
        clearSessionDiagnostics(session);
        return;
    }

    auto* client = new SuLspClient { session };
    session->client = client;
    client->setProgram(executable);
    client->setArguments(serverArguments(session->rootInfo));
    client->setEnvironment(serverEnvironment(session->rootInfo));
    client->setWorkingDirectory(session->rootInfo.root);

    // Signals are scoped to the client that emitted them: after a crash replacement, a late
    // signal from the old QProcess must not act on the new session client.
    QObject::connect(client, &SuLspClient::started, this, [this, session, client]()
    {
        if (session->client == client)
        {
            sendInitialize(session);
        }
    });
    QObject::connect(client, &SuLspClient::response, this,
                     [this, session, client](quint64 token, const QJsonValue& result, const QJsonObject& error)
    {
        if (session->client == client)
        {
            handleResponse(session, token, result, error);
        }
    });
    QObject::connect(client, &SuLspClient::notification, this,
                     [this, session, client](const QString& method, const QJsonObject& params)
    {
        if (session->client == client)
        {
            handleNotification(session, method, params);
        }
    });
    QObject::connect(client, &SuLspClient::serverRequest, this,
                     [this, session, client](const QJsonValue& id, const QString& method, const QJsonObject& params)
    {
        if (session->client == client)
        {
            handleServerRequest(session, id, method, params);
        }
    });
    QObject::connect(client, &SuLspClient::stderrLine, this, [session, client](const QString& line)
    {
        if (session->client == client)
        {
            session->stderrTail = line;
        }
    });
    QObject::connect(client, &SuLspClient::startFailed, this, [this, session, client](const QString& message)
    {
        if (session->client == client)
        {
            handleStartFailure(session, message);
        }
    });
    QObject::connect(client, &SuLspClient::requestFailed, this,
                     [this, session, client](quint64 token, const QString& reason)
    {
        if (session->client == client)
        {
            handleRequestFailed(session, token, reason);
        }
    });
    QObject::connect(client, &SuLspClient::processError, this, [this, session, client](const QString& message)
    {
        if (session->client == client && !session->initialized)
        {
            handleStartFailure(session, message);
        }
    });
    QObject::connect(client, &SuLspClient::finished, this, [this, session, client](int exitCode, QProcess::ExitStatus)
    {
        if (session->client == client)
        {
            handleProcessFinished(session, exitCode);
        }
    });

    QString error;
    if (!client->start(&error))
    {
        handleStartFailure(session, error);
        return;
    }

    setStatus(tr("%1: starting").arg(serverId()));
}

void SuLspSessionService::sendInitialize(Session* session)
{
    if (!session || !session->client || session->stopping)
    {
        return;
    }

    session->initializeTimer->start();
    session->initializeToken = session->client->sendRequest(QStringLiteral("initialize"), initializeParams(session));
    if (session->initializeToken == 0)
    {
        handleStartFailure(session, tr("The initialize request could not be sent."));
    }
}

void SuLspSessionService::flushDocuments(Session* session)
{
    if (!session || !session->initialized || !session->client)
    {
        return;
    }

    for (auto it = session->documents.begin(); it != session->documents.end(); ++it)
    {
        OpenDocument* document = it.value();
        if (!document->opened)
        {
            QJsonObject textDocument;
            textDocument.insert(QStringLiteral("uri"), SuLspConversions::pathToUri(it.key()));
            textDocument.insert(QStringLiteral("languageId"), languageIdForPath(it.key()));
            textDocument.insert(QStringLiteral("version"), document->version);
            textDocument.insert(QStringLiteral("text"), document->text);

            QJsonObject params;
            params.insert(QStringLiteral("textDocument"), textDocument);
            session->client->sendNotification(QStringLiteral("textDocument/didOpen"), params);

            document->opened = true;
            document->lastSentVersion = document->version;
            document->pendingChange = false;
            continue;
        }

        if (document->pendingChange)
        {
            sendDidChange(session, it.key(), document);
        }
    }
}

bool SuLspSessionService::sendDidChange(Session* session, const QString& path, OpenDocument* document)
{
    if (!session || !session->initialized || !session->client || !document || !document->opened)
    {
        return false;
    }

    const int version = qMax(document->version, document->lastSentVersion + 1);
    document->version = version;

    // The server still knows the previous text, so any diagnostics on screen describe
    // positions that may no longer exist. Clear them before sending the new text.
    emit diagnosticsPublished(path, {}, -1);

    QJsonObject textDocument;
    textDocument.insert(QStringLiteral("uri"), SuLspConversions::pathToUri(path));
    textDocument.insert(QStringLiteral("version"), version);

    QJsonObject change;
    change.insert(QStringLiteral("text"), document->text);

    QJsonObject params;
    params.insert(QStringLiteral("textDocument"), textDocument);
    params.insert(QStringLiteral("contentChanges"), QJsonArray { change });

    session->client->sendNotification(QStringLiteral("textDocument/didChange"), params);
    document->lastSentVersion = version;
    document->pendingChange = false;
    return true;
}

void SuLspSessionService::sendPendingChanges(Session* session)
{
    if (!session || !session->initialized || !session->client)
    {
        return;
    }

    const QList<QString> paths = session->documents.keys();
    for (const QString& path : paths)
    {
        OpenDocument* document = session->documents.value(path);
        if (document && document->pendingChange)
        {
            sendDidChange(session, path, document);
        }
    }
}

void SuLspSessionService::clearSessionDiagnostics(Session* session)
{
    if (!session)
    {
        return;
    }

    QSet<QString> paths = session->diagnosticPaths;
    for (auto it = session->documents.begin(); it != session->documents.end(); ++it)
    {
        it.value()->opened = false;
        it.value()->diagnostics.clear();
        paths.insert(it.key());
    }
    session->diagnosticPaths.clear();
    for (const QString& path : std::as_const(paths))
    {
        emit diagnosticsPublished(path, {}, -1);
    }
}

void SuLspSessionService::stopSession(Session* session)
{
    if (!session || session->stopping)
    {
        return;
    }

    session->stopping = true;
    session->initializeTimer->stop();
    session->changeTimer->stop();
    session->restartTimer->stop();

    rejectPending(session, tr("The language session stopped."));
    clearSessionDiagnostics(session);

    if (SuLspClient* client = session->client)
    {
        session->client = nullptr;
        if (client->isRunning())
        {
            if (session->initialized)
            {
                client->sendRequest(QStringLiteral("shutdown"), {});
                if (!client->waitForFinished(ShutdownRequestWaitMs))
                {
                    client->sendNotification(QStringLiteral("exit"), {});
                    if (!client->waitForFinished(ExitWaitMs))
                    {
                        client->kill();
                        client->waitForFinished(ExitWaitMs);
                    }
                }
            }
            else
            {
                client->kill();
                client->waitForFinished(ExitWaitMs);
            }
        }
        client->deleteLater();
    }

    session->initialized = false;
    session->initializeToken = 0;
    session->stopping = false;

    for (auto it = mSessions.begin(); it != mSessions.end();)
    {
        if (it.value() == session)
        {
            it = mSessions.erase(it);
        }
        else
        {
            ++it;
        }
    }

    for (auto it = mPathSessions.begin(); it != mPathSessions.end();)
    {
        if (it.value() == session)
        {
            it = mPathSessions.erase(it);
        }
        else
        {
            ++it;
        }
    }

    session->deleteLater();
}

void SuLspSessionService::handleResponse(Session* session,
                                     quint64 token,
                                     const QJsonValue& result,
                                     const QJsonObject& error)
{
    if (!session || session->stopping)
    {
        return;
    }

    if (token == session->initializeToken && !session->initialized)
    {
        session->initializeTimer->stop();
        session->initializeToken = 0;

        if (!error.isEmpty())
        {
            handleStartFailure(session, errorMessage(error));
            return;
        }

        session->initialized = true;
        if (!session->client)
        {
            return;
        }
        session->serverCapabilities = result.toObject().value(QStringLiteral("capabilities")).toObject();
        session->client->sendNotification(QStringLiteral("initialized"), {});
        setStatus(tr("%1: ready").arg(serverId()));
        flushDocuments(session);
        emit sessionReady(session->rootInfo.root);
        return;
    }

    auto it = session->pending.find(token);
    if (it == session->pending.end())
    {
        return;
    }

    const PendingRequest request = it.value();
    session->pending.erase(it);

    // Some servers (rust-analyzer during its first workspace load) answer a position request
    // with ContentModified while their view of the document catches up. Retry the same request
    // instead of surfacing a failure: the server has not applied the request yet.
    if (!error.isEmpty() && error.value(QStringLiteral("code")).toInt() == ContentModifiedErrorCode &&
        request.contentModifiedRetries < MaximumContentModifiedRetries && !request.method.isEmpty() && session->client)
    {
        const quint64 retryToken = session->client->sendRequest(request.method, request.params);
        if (retryToken != 0)
        {
            PendingRequest retry = request;
            ++retry.contentModifiedRetries;
            session->pending.insert(retryToken, retry);
            return;
        }
    }

    handleRequestResponse(session, token, request, result, error);

    // A failed prewarm never queued its deferred request, so its companion has to go here.
    if (!request.temporaryDocument.isEmpty() && (request.kind != RequestKind::Prewarm || !error.isEmpty()))
    {
        closeDocument(session, request.temporaryDocument);
    }

    if (request.kind == RequestKind::Refresh)
    {
        session->refreshingPaths.remove(request.path);
        flushWaitingRequests(session);
    }
}

void SuLspSessionService::handleRequestResponse(
    Session* session, quint64 token, const PendingRequest& request, const QJsonValue& result, const QJsonObject& error)
{
    Q_UNUSED(token)

    if (!error.isEmpty())
    {
        if (request.kind != RequestKind::Refresh)
        {
            emit requestFailed(request.serviceToken, errorMessage(error));
        }
        return;
    }

    switch (request.kind)
    {
    case RequestKind::Hover:
        emit hoverReady(request.serviceToken, SuLspConversions::hoverFromJson(result));
        break;
    case RequestKind::Definition:
        emit definitionReady(request.serviceToken, SuLspConversions::locationsFromJson(result));
        break;
    case RequestKind::DocumentSymbols:
        emit documentSymbolsReady(request.serviceToken, SuLspConversions::documentSymbolsFromJson(result));
        break;
    case RequestKind::Completion:
        emit completionReady(request.serviceToken, SuLspConversions::completionItemsFromJson(result));
        break;
    case RequestKind::CompletionResolve:
        emit completionResolved(request.serviceToken, SuLspConversions::completionItemFromJson(result));
        break;
    case RequestKind::References:
        emit referencesReady(request.serviceToken, SuLspConversions::locationsFromJson(result));
        break;
    case RequestKind::DocumentHighlights:
        emit documentHighlightsReady(request.serviceToken, SuLspConversions::documentHighlightsFromJson(result));
        break;
    case RequestKind::Rename:
        emit renameReady(request.serviceToken, SuLspConversions::workspaceEditFromJson(result));
        break;
    case RequestKind::Formatting:
        emit formattingReady(request.serviceToken, SuLspConversions::textEditsFromJson(result));
        break;
    case RequestKind::CodeActions:
        emit codeActionsReady(request.serviceToken, convertCodeActions(result));
        break;
    case RequestKind::TypeHierarchy:
    {
        const QList<SuTypeHierarchyItem> items = SuLspConversions::typeHierarchyItemsFromJson(result);
        emit typeHierarchyReady(request.serviceToken, items.isEmpty() ? SuTypeHierarchyItem {} : items.first());
        break;
    }
    case RequestKind::Supertypes:
        emit supertypesReady(request.serviceToken, SuLspConversions::typeHierarchyItemsFromJson(result));
        break;
    case RequestKind::Subtypes:
        emit subtypesReady(request.serviceToken, SuLspConversions::typeHierarchyItemsFromJson(result));
        break;
    case RequestKind::Prewarm:
    {
        if (!session || !session->client)
        {
            closeDocument(session, request.temporaryDocument);
            emit requestFailed(request.serviceToken, tr("The language server is not available."));
            break;
        }

        const quint64 clientToken = session->client->sendRequest(request.deferredMethod, request.deferredParams);
        if (clientToken == 0)
        {
            closeDocument(session, request.temporaryDocument);
            emit requestFailed(request.serviceToken, tr("The language server is not ready yet."));
            break;
        }

        PendingRequest deferred { request.serviceToken, request.deferredPath, request.deferredKind,
                                  request.temporaryDocument };
        deferred.method = request.deferredMethod;
        deferred.params = request.deferredParams;
        session->pending.insert(clientToken, deferred);
        break;
    }
    case RequestKind::Refresh:
        break;
    }
}

void SuLspSessionService::rejectPending(Session* session, const QString& reason)
{
    if (!session)
    {
        return;
    }

    const QList<PendingRequest> pending = session->pending.values();
    session->pending.clear();
    const QList<PendingRequest> waiting = session->waiting;
    session->waiting.clear();
    session->refreshingPaths.clear();
    for (const PendingRequest& request : pending)
    {
        if (request.kind != RequestKind::Refresh)
        {
            emit requestFailed(request.serviceToken, reason);
        }
        if (!request.temporaryDocument.isEmpty())
        {
            closeDocument(session, request.temporaryDocument);
        }
    }
    for (const PendingRequest& request : waiting)
    {
        emit requestFailed(request.serviceToken, reason);
    }
}

void SuLspSessionService::rejectPending(Session* session, const QString& path, const QString& reason)
{
    if (!session)
    {
        return;
    }

    for (auto it = session->pending.begin(); it != session->pending.end();)
    {
        if (it.value().path == path)
        {
            const QString temporary = it.value().temporaryDocument;
            emit requestFailed(it.value().serviceToken, reason);
            it = session->pending.erase(it);
            if (!temporary.isEmpty())
            {
                closeDocument(session, temporary);
            }
        }
        else
        {
            ++it;
        }
    }

    for (auto it = session->waiting.begin(); it != session->waiting.end();)
    {
        if (it->path == path)
        {
            emit requestFailed(it->serviceToken, reason);
            it = session->waiting.erase(it);
        }
        else
        {
            ++it;
        }
    }
}

void SuLspSessionService::handleRequestFailed(Session* session, quint64 token, const QString& reason)
{
    if (!session)
    {
        return;
    }

    auto it = session->pending.find(token);
    if (it == session->pending.end())
    {
        return;
    }

    const PendingRequest request = it.value();
    session->pending.erase(it);
    if (request.kind != RequestKind::Refresh)
    {
        emit requestFailed(request.serviceToken, reason);
    }
    if (!request.temporaryDocument.isEmpty())
    {
        closeDocument(session, request.temporaryDocument);
    }
    if (request.kind == RequestKind::Refresh)
    {
        session->refreshingPaths.remove(request.path);
        flushWaitingRequests(session);
    }
}

quint64 SuLspSessionService::sendRequest(Session* session,
                                     RequestKind kind,
                                     const QString& path,
                                     const QString& method,
                                     const QJsonObject& params,
                                     const QString& temporaryDocument)
{
    if (!session || !session->initialized || !session->client)
    {
        return 0;
    }

    const quint64 clientToken = session->client->sendRequest(method, params);
    if (clientToken == 0)
    {
        return 0;
    }

    const quint64 serviceToken = mNextRequestToken++;
    PendingRequest request { serviceToken, path, kind, temporaryDocument };
    request.method = method;
    request.params = params;
    session->pending.insert(clientToken, request);
    return serviceToken;
}

quint64 SuLspSessionService::sendRequestAfterPrewarm(Session* session,
                                                 RequestKind kind,
                                                 const QString& path,
                                                 const QString& method,
                                                 const QJsonObject& params,
                                                 const QString& companion)
{
    if (!session || !session->initialized || !session->client)
    {
        if (!companion.isEmpty())
        {
            closeDocument(session, companion);
        }
        return 0;
    }

    const quint64 serviceToken = mNextRequestToken++;
    if (!startRequestAfterPrewarm(session, serviceToken, kind, path, method, params, companion))
    {
        return 0;
    }
    return serviceToken;
}

bool SuLspSessionService::startRequestAfterPrewarm(Session* session,
                                                quint64 serviceToken,
                                                RequestKind kind,
                                                const QString& path,
                                                const QString& method,
                                                const QJsonObject& params,
                                                const QString& companion)
{
    if (!session || !session->initialized || !session->client)
    {
        if (!companion.isEmpty())
        {
            closeDocument(session, companion);
        }
        return false;
    }

    if (companion.isEmpty())
    {
        const quint64 clientToken = session->client->sendRequest(method, params);
        if (clientToken == 0)
        {
            return false;
        }
        PendingRequest request { serviceToken, path, kind };
        request.method = method;
        request.params = params;
        session->pending.insert(clientToken, request);
        return true;
    }

    // Opening the companion makes it part of the dynamic index only after its AST has been
    // built. A documentSymbol request is the cheapest barrier that guarantees that; the real
    // query follows from the Prewarm response.
    QJsonObject document;
    document.insert(QStringLiteral("uri"), SuLspConversions::pathToUri(companion));
    QJsonObject prewarmParams;
    prewarmParams.insert(QStringLiteral("textDocument"), document);

    const quint64 clientToken =
        session->client->sendRequest(QStringLiteral("textDocument/documentSymbol"), prewarmParams);
    if (clientToken == 0)
    {
        closeDocument(session, companion);
        return false;
    }

    PendingRequest request { serviceToken, path, RequestKind::Prewarm, companion };
    request.deferredKind = kind;
    request.deferredPath = path;
    request.deferredMethod = method;
    request.deferredParams = params;
    request.method = QStringLiteral("textDocument/documentSymbol");
    request.params = prewarmParams;
    session->pending.insert(clientToken, request);
    return true;
}

QJsonObject SuLspSessionService::positionParams(const QString& path, const SuTextPosition& position) const
{
    QJsonObject textDocument;
    textDocument.insert(QStringLiteral("uri"), SuLspConversions::pathToUri(path));

    QJsonObject params;
    params.insert(QStringLiteral("textDocument"), textDocument);
    params.insert(QStringLiteral("position"), SuLspConversions::positionToJson(position));
    return params;
}

quint64 SuLspSessionService::requestHover(const QString& path, const SuTextPosition& position)
{
    Session* session = mPathSessions.value(path);
    if (!session || !session->documents.value(path) || !session->documents.value(path)->opened)
    {
        return 0;
    }

    return sendRequest(session, RequestKind::Hover, path, QStringLiteral("textDocument/hover"),
                       positionParams(path, position));
}

quint64 SuLspSessionService::requestDefinition(const QString& path, const SuTextPosition& position)
{
    Session* session = mPathSessions.value(path);
    if (!session || !session->documents.value(path) || !session->documents.value(path)->opened)
    {
        return 0;
    }

    return sendRequest(session, RequestKind::Definition, path, QStringLiteral("textDocument/definition"),
                       positionParams(path, position));
}

quint64 SuLspSessionService::requestDocumentSymbols(const QString& path)
{
    Session* session = mPathSessions.value(path);
    if (!session || !session->documents.value(path) || !session->documents.value(path)->opened)
    {
        return 0;
    }

    QJsonObject textDocument;
    textDocument.insert(QStringLiteral("uri"), SuLspConversions::pathToUri(path));

    QJsonObject params;
    params.insert(QStringLiteral("textDocument"), textDocument);
    return sendRequest(session, RequestKind::DocumentSymbols, path, QStringLiteral("textDocument/documentSymbol"),
                       params);
}

quint64 SuLspSessionService::requestReferences(const QString& path, const SuTextPosition& position, bool includeDeclaration)
{
    Session* session = mPathSessions.value(path);
    if (!session || !session->documents.value(path) || !session->documents.value(path)->opened)
    {
        return 0;
    }

    // Rename is built on this answer, so the source/header pair must be part of it even when
    // the background index has not reached the companion yet. Open it for the request and let
    // handleResponse() close it again.
    sendPendingChanges(session);

    QJsonObject context;
    context.insert(QStringLiteral("includeDeclaration"), includeDeclaration);

    QJsonObject params = positionParams(path, position);
    params.insert(QStringLiteral("context"), context);

    // clangd ignores watched-file notifications and only refreshes a closed file's index shard
    // after it parses that file again. Those refresh barriers are already in flight after a
    // workspace-wide rewrite; answer the query only after they finish so its result includes
    // the rewritten closed files.
    if (!session->refreshingPaths.isEmpty())
    {
        const quint64 serviceToken = mNextRequestToken++;
        PendingRequest request { serviceToken, path, RequestKind::References };
        request.method = QStringLiteral("textDocument/references");
        request.params = params;
        session->waiting.append(request);
        return serviceToken;
    }

    const QString companion = openQueryCompanion(session, path);
    return sendRequestAfterPrewarm(session, RequestKind::References, path, QStringLiteral("textDocument/references"),
                                   params, companion);
}

quint64 SuLspSessionService::requestDocumentHighlights(const QString& path, const SuTextPosition& position)
{
    Session* session = mPathSessions.value(path);
    if (!session || !session->documents.value(path) || !session->documents.value(path)->opened)
    {
        return 0;
    }

    // The occurrence query describes the current text; a debounced didChange must not leave
    // the server answering for the previous version.
    sendPendingChanges(session);
    return sendRequest(session, RequestKind::DocumentHighlights, path, QStringLiteral("textDocument/documentHighlight"),
                       positionParams(path, position));
}

quint64 SuLspSessionService::requestRename(const QString& path, const SuTextPosition& position, const QString& newName)
{
    Session* session = mPathSessions.value(path);
    if (!session || !session->documents.value(path) || !session->documents.value(path)->opened)
    {
        return 0;
    }

    // A rename uses the server's current text for the positions. Flush a debounced didChange
    // first, otherwise the server may answer against an older version of the document.
    sendPendingChanges(session);
    const QString companion = openQueryCompanion(session, path);

    QJsonObject params = positionParams(path, position);
    params.insert(QStringLiteral("newName"), newName);
    return sendRequestAfterPrewarm(session, RequestKind::Rename, path, QStringLiteral("textDocument/rename"), params,
                                   companion);
}

quint64 SuLspSessionService::requestFormatting(const QString& path)
{
    Session* session = mPathSessions.value(path);
    if (!session || !session->documents.value(path) || !session->documents.value(path)->opened)
    {
        return 0;
    }

    // Formatting ranges describe the server's current text. Flush the debounced didChange so
    // the expected-text check in the editor does not reject a valid answer.
    sendPendingChanges(session);

    QJsonObject textDocument;
    textDocument.insert(QStringLiteral("uri"), SuLspConversions::pathToUri(path));

    QJsonObject params;
    params.insert(QStringLiteral("textDocument"), textDocument);
    params.insert(QStringLiteral("options"), formattingOptions());
    return sendRequest(session, RequestKind::Formatting, path, QStringLiteral("textDocument/formatting"), params);
}

quint64 SuLspSessionService::requestRangeFormatting(const QString& path, const SuRange& range)
{
    Session* session = mPathSessions.value(path);
    if (!session || !session->documents.value(path) || !session->documents.value(path)->opened)
    {
        return 0;
    }

    // Same version rule as whole-document formatting.
    sendPendingChanges(session);

    QJsonObject textDocument;
    textDocument.insert(QStringLiteral("uri"), SuLspConversions::pathToUri(path));

    QJsonObject params;
    params.insert(QStringLiteral("textDocument"), textDocument);
    params.insert(QStringLiteral("range"), SuLspConversions::rangeToJson(range));
    params.insert(QStringLiteral("options"), formattingOptions());
    return sendRequest(session, RequestKind::Formatting, path, QStringLiteral("textDocument/rangeFormatting"), params);
}

quint64 SuLspSessionService::requestCodeActions(const QString& path, const SuRange& range)
{
    Session* session = mPathSessions.value(path);
    OpenDocument* document = session ? session->documents.value(path) : nullptr;
    if (!session || !document || !document->opened)
    {
        return 0;
    }

    // Actions are computed for the current text and its published diagnostics; flush a
    // debounced change first, as rename/format do.
    sendPendingChanges(session);

    QJsonArray diagnostics;
    for (const SuDiagnostic& diagnostic : std::as_const(document->diagnostics))
    {
        if (rangesOverlap(diagnostic.range, range))
        {
            diagnostics.append(SuLspConversions::diagnosticToJson(diagnostic));
        }
    }
    if (diagnostics.isEmpty())
    {
        // A caret can sit just outside the diagnostic range (for example after clicking a
        // Problems row). The server still needs diagnostic context, so offer the document's
        // diagnostics rather than silently returning no actions.
        for (const SuDiagnostic& diagnostic : std::as_const(document->diagnostics))
        {
            diagnostics.append(SuLspConversions::diagnosticToJson(diagnostic));
        }
    }

    QJsonObject context;
    context.insert(QStringLiteral("diagnostics"), diagnostics);

    QJsonObject textDocument;
    textDocument.insert(QStringLiteral("uri"), SuLspConversions::pathToUri(path));

    QJsonObject params;
    params.insert(QStringLiteral("textDocument"), textDocument);
    params.insert(QStringLiteral("range"), SuLspConversions::rangeToJson(range));
    params.insert(QStringLiteral("context"), context);
    return sendRequest(session, RequestKind::CodeActions, path, QStringLiteral("textDocument/codeAction"), params);
}

quint64 SuLspSessionService::requestTypeHierarchy(const QString& path, const SuTextPosition& position)
{
    Session* session = mPathSessions.value(path);
    if (!session || !session->documents.value(path) || !session->documents.value(path)->opened)
    {
        return 0;
    }

    const QJsonValue provider = session->serverCapabilities.value(QStringLiteral("typeHierarchyProvider"));
    if (!provider.toBool() && !provider.isObject())
    {
        return 0;
    }

    sendPendingChanges(session);
    return sendRequest(session, RequestKind::TypeHierarchy, path, QStringLiteral("textDocument/prepareTypeHierarchy"),
                       positionParams(path, position));
}

quint64 SuLspSessionService::requestSupertypes(const QString& contextPath, const SuTypeHierarchyItem& item)
{
    Session* session = mPathSessions.value(contextPath);
    if (!session || !session->initialized || !session->client)
    {
        return 0;
    }

    const QJsonValue provider = session->serverCapabilities.value(QStringLiteral("typeHierarchyProvider"));
    if (!provider.toBool() && !provider.isObject())
    {
        return 0;
    }

    sendPendingChanges(session);
    QJsonObject params;
    params.insert(QStringLiteral("item"), SuLspConversions::typeHierarchyItemToJson(item));
    return sendRequest(session, RequestKind::Supertypes, contextPath, QStringLiteral("typeHierarchy/supertypes"),
                       params);
}

quint64 SuLspSessionService::requestSubtypes(const QString& contextPath, const SuTypeHierarchyItem& item)
{
    Session* session = mPathSessions.value(contextPath);
    if (!session || !session->initialized || !session->client)
    {
        return 0;
    }

    const QJsonValue provider = session->serverCapabilities.value(QStringLiteral("typeHierarchyProvider"));
    if (!provider.toBool() && !provider.isObject())
    {
        return 0;
    }

    sendPendingChanges(session);
    QJsonObject params;
    params.insert(QStringLiteral("item"), SuLspConversions::typeHierarchyItemToJson(item));
    return sendRequest(session, RequestKind::Subtypes, contextPath, QStringLiteral("typeHierarchy/subtypes"), params);
}

quint64 SuLspSessionService::requestCompletion(const QString& path, const SuTextPosition& position)
{
    Session* session = mPathSessions.value(path);
    if (!session || !session->documents.value(path) || !session->documents.value(path)->opened)
    {
        return 0;
    }

    // Automatic completion fires right after typing, so a debounced didChange must not leave
    // the server answering for the previous text (for example before the typed `.` or `->`).
    sendPendingChanges(session);

    QJsonObject context;
    context.insert(QStringLiteral("triggerKind"), 1);

    QJsonObject params = positionParams(path, position);
    params.insert(QStringLiteral("context"), context);
    return sendRequest(session, RequestKind::Completion, path, QStringLiteral("textDocument/completion"), params);
}

quint64 SuLspSessionService::requestCompletionResolve(const QString& path, const SuCompletionItem& item)
{
    if (item.payload.isEmpty())
    {
        return 0;
    }

    Session* session = mPathSessions.value(path);
    if (!session || !session->initialized || !session->documents.value(path) || !session->documents.value(path)->opened)
    {
        return 0;
    }

    // Servers that do not resolve completion items return the full item in the completion
    // answer; do not trade a round trip for nothing.
    const QJsonObject completionProvider =
        session->serverCapabilities.value(QStringLiteral("completionProvider")).toObject();
    if (!completionProvider.value(QStringLiteral("resolveProvider")).toBool())
    {
        return 0;
    }

    return sendRequest(session, RequestKind::CompletionResolve, path, QStringLiteral("completionItem/resolve"),
                       item.payload);
}

void SuLspSessionService::handleNotification(Session* session, const QString& method, const QJsonObject& params)
{
    if (!session || session->stopping)
    {
        return;
    }

    if (method == QStringLiteral("textDocument/publishDiagnostics"))
    {
        dispatchDiagnostics(session, SuLspConversions::uriToPath(params.value(QStringLiteral("uri")).toString()),
                            params);
        return;
    }

    if (method == QStringLiteral("window/showMessage"))
    {
        const QString message = params.value(QStringLiteral("message")).toString();
        if (!message.isEmpty())
        {
            setStatus(message);
        }
    }

    QString status;
    if (handleNotificationExtra(method, params, &status) && !status.isEmpty())
    {
        setStatus(status);
    }
}

void SuLspSessionService::dispatchDiagnostics(Session* session, const QString& path, const QJsonObject& params)
{
    if (!session || path.isEmpty() || session->stopping)
    {
        return;
    }

    OpenDocument* document = session->documents.value(path);
    if (document && document->refreshOnly)
    {
        return;
    }
    if (!document && !acceptsDiagnosticsForClosedPath(path, session->rootInfo))
    {
        return;
    }

    const int version = params.value(QStringLiteral("version")).toInt(-1);
    if (document)
    {
        if (version >= 0)
        {
            if (version != document->lastSentVersion)
            {
                return;
            }
        }
        else if (document->pendingChange)
        {
            return;
        }
    }

    const QList<SuDiagnostic> diagnostics =
        SuLspConversions::diagnosticsFromJson(params.value(QStringLiteral("diagnostics")).toArray());
    if (document)
    {
        document->diagnostics = diagnostics;
    }

    session->diagnosticPaths.insert(path);
    const int effectiveVersion = version >= 0 ? version : (document ? document->lastSentVersion : 0);
    emit diagnosticsPublished(path, diagnostics, effectiveVersion);
}

void SuLspSessionService::handleServerRequest(Session* session,
                                          const QJsonValue& id,
                                          const QString& method,
                                          const QJsonObject& params)
{
    if (!session || !session->client)
    {
        return;
    }

    if (method == QStringLiteral("workspace/configuration"))
    {
        QJsonArray result;
        for (const QJsonValue& item : params.value(QStringLiteral("items")).toArray())
        {
            const QString section = item.toObject().value(QStringLiteral("section")).toString();
            result.append(configurationForSection(section, session->rootInfo));
        }
        session->client->sendResponse(id, result);
        return;
    }

    if (method == QStringLiteral("client/registerCapability") ||
        method == QStringLiteral("client/unregisterCapability") ||
        method == QStringLiteral("window/workDoneProgress/create"))
    {
        session->client->sendResponse(id, QJsonValue {});
        return;
    }

    if (method == QStringLiteral("workspace/workspaceFolders"))
    {
        QJsonArray folders;
        if (!session->rootInfo.root.isEmpty())
        {
            QJsonObject folder;
            folder.insert(QStringLiteral("uri"), SuLspConversions::pathToUri(session->rootInfo.root));
            folder.insert(QStringLiteral("name"), QFileInfo { session->rootInfo.root }.fileName());
            folders.append(folder);
        }
        session->client->sendResponse(id, folders);
        return;
    }

    QJsonValue extraResult;
    if (handleServerRequestExtra(method, params, &extraResult))
    {
        session->client->sendResponse(id, extraResult);
        return;
    }

    session->client->sendErrorResponse(id, -32601, tr("Method not found: %1").arg(method));
}

QJsonValue SuLspSessionService::configurationForSection(const QString& section, const SuLspRoot& root) const
{
    Q_UNUSED(section)
    Q_UNUSED(root)
    return QJsonObject {};
}

void SuLspSessionService::handleInitializeTimeout(Session* session)
{
    if (!session || session->stopping || session->initialized)
    {
        return;
    }

    handleStartFailure(session, tr("The language server did not answer the handshake in time."));
}

void SuLspSessionService::handleStartFailure(Session* session, const QString& reason)
{
    if (!session || session->stopping || session->failedPermanently)
    {
        return;
    }

    session->failedPermanently = true;
    session->initialized = false;
    session->initializeTimer->stop();
    session->changeTimer->stop();
    session->restartTimer->stop();
    session->initializeToken = 0;

    rejectPending(session, reason.isEmpty() ? tr("The language server is unavailable.") : reason);
    clearSessionDiagnostics(session);

    if (session->client)
    {
        SuLspClient* client = session->client;
        session->client = nullptr;
        if (client->isRunning())
        {
            client->kill();
            client->waitForFinished(ExitWaitMs);
        }
        client->deleteLater();
    }

    setStatus(reason.isEmpty() ? tr("%1: unavailable").arg(serverId()) : tr("%1: %2").arg(serverId(), reason));
}

void SuLspSessionService::handleProcessFinished(Session* session, int exitCode)
{
    Q_UNUSED(exitCode)

    if (!session || session->stopping || session->failedPermanently)
    {
        return;
    }

    if (session->client)
    {
        SuLspClient* client = session->client;
        session->client = nullptr;
        client->deleteLater();
    }

    session->initialized = false;
    session->initializeToken = 0;
    rejectPending(session, tr("The language server stopped."));
    clearSessionDiagnostics(session);
    scheduleCrashRestart(session);
}

void SuLspSessionService::scheduleCrashRestart(Session* session)
{
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (session->crashedBefore && now - session->lastCrashMs < RepeatCrashWindowMs)
    {
        session->autoRestartBlocked = true;
        setStatus(tr("%1: stopped after repeated crashes").arg(serverId()));
        return;
    }

    session->crashedBefore = true;
    session->lastCrashMs = now;
    setStatus(tr("%1: restarting").arg(serverId()));
    session->restartTimer->start();
}

void SuLspSessionService::setStatus(const QString& status)
{
    if (mStatus == status)
    {
        return;
    }

    mStatus = status;
    emit statusChanged(status);
}

QJsonObject SuLspSessionService::initializeParams(const Session* session) const
{
    QJsonObject synchronization;
    synchronization.insert(QStringLiteral("dynamicRegistration"), false);
    synchronization.insert(QStringLiteral("willSave"), false);
    synchronization.insert(QStringLiteral("didSave"), true);
    synchronization.insert(QStringLiteral("willSaveWaitUntil"), false);

    QJsonObject publishDiagnostics;
    publishDiagnostics.insert(QStringLiteral("versionSupport"), true);
    publishDiagnostics.insert(QStringLiteral("relatedInformation"), false);

    QJsonObject hover;
    hover.insert(QStringLiteral("dynamicRegistration"), false);
    hover.insert(QStringLiteral("contentFormat"),
                 QJsonArray { QStringLiteral("markdown"), QStringLiteral("plaintext") });

    QJsonObject definition;
    definition.insert(QStringLiteral("dynamicRegistration"), false);
    definition.insert(QStringLiteral("linkSupport"), true);

    QJsonObject documentSymbol;
    documentSymbol.insert(QStringLiteral("dynamicRegistration"), false);
    documentSymbol.insert(QStringLiteral("hierarchicalDocumentSymbolSupport"), true);

    QJsonObject completionItem;
    // Function completion carries its parameters and a final tab stop as a snippet. The
    // editor expands it to plain text (SuLspConversions::completionItemFromObject), so the
    // inserted call keeps its arguments without an inline snippet engine.
    completionItem.insert(QStringLiteral("snippetSupport"), true);
    completionItem.insert(QStringLiteral("documentationFormat"), QJsonArray { QStringLiteral("plaintext") });

    QJsonObject completion;
    completion.insert(QStringLiteral("dynamicRegistration"), false);
    completion.insert(QStringLiteral("completionItem"), completionItem);

    QJsonObject textDocument;
    textDocument.insert(QStringLiteral("synchronization"), synchronization);
    textDocument.insert(QStringLiteral("publishDiagnostics"), publishDiagnostics);
    textDocument.insert(QStringLiteral("hover"), hover);
    textDocument.insert(QStringLiteral("definition"), definition);
    textDocument.insert(QStringLiteral("documentSymbol"), documentSymbol);
    textDocument.insert(QStringLiteral("completion"), completion);

    QJsonObject capabilities;
    capabilities.insert(QStringLiteral("workspace"),
                        QJsonObject { { QStringLiteral("didChangeWatchedFiles"),
                                        QJsonObject { { QStringLiteral("dynamicRegistration"), false } } } });
    capabilities.insert(QStringLiteral("textDocument"), textDocument);

    QJsonObject params;
    params.insert(QStringLiteral("processId"), static_cast<qint64>(QCoreApplication::applicationPid()));
    params.insert(QStringLiteral("clientInfo"), QJsonObject { { QStringLiteral("name"), QStringLiteral("gusu") },
                                                              { QStringLiteral("version"),
                                                                QString::fromLatin1(gusuVersion()) } });
    params.insert(QStringLiteral("capabilities"), capabilities);
    params.insert(QStringLiteral("trace"), QStringLiteral("off"));

    if (!session->rootInfo.root.isEmpty())
    {
        const QString uri = SuLspConversions::pathToUri(session->rootInfo.root);
        params.insert(QStringLiteral("rootUri"), uri);
        params.insert(QStringLiteral("rootPath"), session->rootInfo.root);
    }

    extendInitializeParams(params, session->rootInfo);
    return params;
}

QProcessEnvironment SuLspSessionService::serverEnvironment(const SuLspRoot& root) const
{
    Q_UNUSED(root)
    return {};
}

bool SuLspSessionService::prepare(QString* error)
{
    Q_UNUSED(error)
    return true;
}

void SuLspSessionService::extendInitializeParams(QJsonObject& params, const SuLspRoot& root) const
{
    Q_UNUSED(params)
    Q_UNUSED(root)
}

QString SuLspSessionService::queryCompanion(const QString& path) const
{
    Q_UNUSED(path)
    return {};
}

QList<SuCodeAction> SuLspSessionService::convertCodeActions(const QJsonValue& value) const
{
    return SuLspConversions::codeActionsFromJson(value);
}

bool SuLspSessionService::acceptsDiagnosticsForClosedPath(const QString& path, const SuLspRoot& root) const
{
    Q_UNUSED(path)
    Q_UNUSED(root)
    return false;
}

bool SuLspSessionService::handleNotificationExtra(const QString& method, const QJsonObject& params, QString* status)
{
    Q_UNUSED(method)
    Q_UNUSED(params)
    Q_UNUSED(status)
    return false;
}

bool SuLspSessionService::handleServerRequestExtra(const QString& method, const QJsonObject& params,
                                                   QJsonValue* result)
{
    Q_UNUSED(method)
    Q_UNUSED(params)
    Q_UNUSED(result)
    return false;
}

QString SuLspSessionService::sessionKeyFor(const SuLspRoot& root) const
{
    return canonicalOrAbsolute(root.root) + QLatin1Char { '|' } + canonicalOrAbsolute(root.auxiliary);
}

QList<SuLspProject> SuLspSessionService::projectRoots() const
{
    QList<SuLspProject> roots;
    roots.reserve(mProjectRoots.size());
    for (auto it = mProjectRoots.cbegin(); it != mProjectRoots.cend(); ++it)
    {
        roots.append({ it.key(), it.value() });
    }
    return roots;
}

void SuLspSessionService::refreshProjects()
{
    mProjectRoots.clear();
    if (!projectManager->isInitialized())
    {
        return;
    }

    const auto projects = projectManager->allProjects();
    for (auto it = projects.cbegin(); it != projects.cend(); ++it)
    {
        SuProject* project = it.value();
        if (project && !project->location().isEmpty())
        {
            mProjectRoots.insert(it.key(), normalizedPath(project->location()));
        }
    }
}

QT_END_NAMESPACE
