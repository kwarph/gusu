// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"
#include "SuLspFrameParser.h"

#include <QHash>
#include <QJsonObject>
#include <QJsonValue>
#include <QObject>
#include <QProcess>
#include <QProcessEnvironment>
#include <QString>
#include <QStringList>

QT_BEGIN_NAMESPACE

/**
 * @class SuLspClient
 * @brief Speaks JSON-RPC over the stdio of one language server process.
 *
 * @details Owns the QProcess, frames what the server writes with SuLspFrameParser and turns
 * JSON-RPC messages into Qt signals. Requests get a number the caller keeps; the matching
 * response arrives with the same number, and requests still in flight when the process dies
 * are answered through requestFailed() instead of being left hanging.
 *
 * The client is asynchronous: the process runs on the GUI thread and every read is small and
 * non-blocking, so nothing here waits for a server while the interface runs. waitForFinished()
 * exists only for the bounded shutdown path. The client contains no knowledge of a particular
 * server: program, arguments and working directory are supplied by its owner.
 */
class GUSU_EXPORT SuLspClient : public QObject
{
    Q_OBJECT
public:
    explicit SuLspClient(QObject* parent = nullptr);
    ~SuLspClient() override;

    void setProgram(const QString& program);
    void setArguments(const QStringList& arguments);
    void setWorkingDirectory(const QString& directory);

    /// Extra environment variables applied when the process is created; call before start().
    void setEnvironment(const QProcessEnvironment& environment);
    QString program() const;

    /// Starts the process; failure to start arrives as startFailed().
    bool start(QString* error = nullptr);
    bool isRunning() const;
    qint64 processId() const;

    /// Sends a request and returns its token, or 0 when the message could not be written.
    quint64 sendRequest(const QString& method, const QJsonObject& params);
    void sendNotification(const QString& method, const QJsonObject& params);
    void sendResponse(const QJsonValue& id, const QJsonValue& result);
    void sendErrorResponse(const QJsonValue& id, int code, const QString& message);

    /// The id the next request will use; lets an owner keep tokens unique across clients.
    void setNextToken(quint64 token);
    quint64 nextToken() const;

    /// Bounded wait used while shutting down; returns as soon as the process is gone.
    bool waitForFinished(int timeoutMs = 3000);
    void terminate();
    void kill();

signals:
    void started();
    void finished(int exitCode, QProcess::ExitStatus exitStatus);
    void response(quint64 token, const QJsonValue& result, const QJsonObject& error);
    void notification(const QString& method, const QJsonObject& params);
    void serverRequest(const QJsonValue& id, const QString& method, const QJsonObject& params);
    void requestFailed(quint64 token, const QString& reason);
    void stderrLine(const QString& line);
    void processError(const QString& message);
    void startFailed(const QString& message);

private:
    void ensureProcess();
    void handleReadyRead();
    void handleStandardError();
    void handleMessage(const QJsonObject& message);
    void rejectPending(const QString& reason);
    bool writeMessage(const QJsonObject& message);

private:
    QProcess* mProcess { nullptr };
    SuLspFrameParser mParser;
    QHash<quint64, QString> mPending;
    QString mProgram;
    QStringList mArguments;
    QString mWorkingDirectory;
    QProcessEnvironment mEnvironment;
    QByteArray mStderrBuffer;
    quint64 mNextToken { 1 };
    QString mRegistryId;
    bool mProtocolBroken { false };
};

QT_END_NAMESPACE
