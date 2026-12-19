// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuLspClient.h"

#include "SuProcessRegistry.h"

#include <QJsonDocument>
#include <QFileInfo>
#include <QJsonParseError>

QT_BEGIN_NAMESPACE

namespace
{
constexpr int MaximumStderrLineBytes { 8 * 1024 };
} // namespace

SuLspClient::SuLspClient(QObject* parent) :
    QObject { parent }
{
}

SuLspClient::~SuLspClient()
{
    if (!mRegistryId.isEmpty())
    {
        SuProcessRegistry::instance()->removeProcess(mRegistryId);
        mRegistryId.clear();
    }
    if (mProcess)
    {
        QObject::disconnect(mProcess, nullptr, this, nullptr);
        if (mProcess->state() != QProcess::NotRunning)
        {
            mProcess->kill();
            mProcess->waitForFinished(300);
        }
        delete mProcess;
        mProcess = nullptr;
    }
}

void SuLspClient::setProgram(const QString& program)
{
    mProgram = program;
}

void SuLspClient::setArguments(const QStringList& arguments)
{
    mArguments = arguments;
}

void SuLspClient::setEnvironment(const QProcessEnvironment& environment)
{
    mEnvironment = environment;
}

void SuLspClient::setWorkingDirectory(const QString& directory)
{
    mWorkingDirectory = directory;
}

QString SuLspClient::program() const
{
    return mProgram;
}

void SuLspClient::ensureProcess()
{
    if (mProcess)
    {
        return;
    }

    mProcess = new QProcess { this };
    mProcess->setProcessChannelMode(QProcess::SeparateChannels);
    if (!mEnvironment.isEmpty())
    {
        mProcess->setProcessEnvironment(mEnvironment);
    }

    QObject::connect(mProcess, &QProcess::started, this, [this]()
    {
        SuProcessInfo info;
        info.kind = SuProcessKind::LanguageServer;
        info.label = QFileInfo { mProgram }.fileName().isEmpty() ? mProgram : QFileInfo { mProgram }.fileName();
        info.program = mProgram;
        info.arguments = mArguments;
        info.workingDirectory = mWorkingDirectory;
        info.pid = mProcess ? mProcess->processId() : 0;
        mRegistryId = SuProcessRegistry::instance()->addProcess(info, [this](bool force)
        {
            if (force)
            {
                kill();
            }
            else
            {
                terminate();
            }
        });
        emit started();
    });
    QObject::connect(mProcess, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
                     [this](int exitCode, QProcess::ExitStatus exitStatus)
    {
        if (!mRegistryId.isEmpty())
        {
            SuProcessRegistry::instance()->removeProcess(mRegistryId);
            mRegistryId.clear();
        }
        rejectPending(QStringLiteral("The language server stopped."));
        emit finished(exitCode, exitStatus);
    });
    QObject::connect(mProcess, &QProcess::readyReadStandardOutput, this, &SuLspClient::handleReadyRead);
    QObject::connect(mProcess, &QProcess::readyReadStandardError, this, &SuLspClient::handleStandardError);
    QObject::connect(mProcess, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error)
    {
        if (error == QProcess::FailedToStart)
        {
            emit startFailed(QStringLiteral("The language server process could not be started."));
            return;
        }

        emit processError(QStringLiteral("The language server process reported an error."));
    });
}

bool SuLspClient::start(QString* error)
{
    if (mProgram.isEmpty())
    {
        if (error)
        {
            *error = QStringLiteral("No language server program is configured.");
        }
        return false;
    }

    ensureProcess();
    if (mProcess->state() != QProcess::NotRunning)
    {
        if (error)
        {
            *error = QStringLiteral("The language server is already running.");
        }
        return false;
    }

    mParser.reset();
    mProtocolBroken = false;
    mProcess->setProgram(mProgram);
    mProcess->setArguments(mArguments);
    mProcess->setWorkingDirectory(mWorkingDirectory);
    mProcess->start();
    return true;
}

bool SuLspClient::isRunning() const
{
    return mProcess && mProcess->state() != QProcess::NotRunning;
}

qint64 SuLspClient::processId() const
{
    return mProcess ? mProcess->processId() : 0;
}

quint64 SuLspClient::sendRequest(const QString& method, const QJsonObject& params)
{
    const quint64 token = mNextToken++;
    QJsonObject message;
    message.insert(QStringLiteral("jsonrpc"), QStringLiteral("2.0"));
    message.insert(QStringLiteral("id"), static_cast<qint64>(token));
    message.insert(QStringLiteral("method"), method);
    message.insert(QStringLiteral("params"), params);

    if (!writeMessage(message))
    {
        emit requestFailed(token, QStringLiteral("The request could not be sent."));
        return 0;
    }

    mPending.insert(token, method);
    return token;
}

void SuLspClient::sendNotification(const QString& method, const QJsonObject& params)
{
    QJsonObject message;
    message.insert(QStringLiteral("jsonrpc"), QStringLiteral("2.0"));
    message.insert(QStringLiteral("method"), method);
    message.insert(QStringLiteral("params"), params);
    writeMessage(message);
}

void SuLspClient::sendResponse(const QJsonValue& id, const QJsonValue& result)
{
    QJsonObject message;
    message.insert(QStringLiteral("jsonrpc"), QStringLiteral("2.0"));
    message.insert(QStringLiteral("id"), id);
    message.insert(QStringLiteral("result"), result);
    writeMessage(message);
}

void SuLspClient::sendErrorResponse(const QJsonValue& id, int code, const QString& message)
{
    QJsonObject error;
    error.insert(QStringLiteral("code"), code);
    error.insert(QStringLiteral("message"), message);

    QJsonObject response;
    response.insert(QStringLiteral("jsonrpc"), QStringLiteral("2.0"));
    response.insert(QStringLiteral("id"), id);
    response.insert(QStringLiteral("error"), error);
    writeMessage(response);
}

void SuLspClient::setNextToken(quint64 token)
{
    mNextToken = qMax<quint64>(1, token);
}

quint64 SuLspClient::nextToken() const
{
    return mNextToken;
}

bool SuLspClient::waitForFinished(int timeoutMs)
{
    if (!mProcess || mProcess->state() == QProcess::NotRunning)
    {
        return true;
    }

    return mProcess->waitForFinished(timeoutMs);
}

void SuLspClient::terminate()
{
    if (mProcess && mProcess->state() != QProcess::NotRunning)
    {
        mProcess->terminate();
    }
}

void SuLspClient::kill()
{
    if (mProcess && mProcess->state() != QProcess::NotRunning)
    {
        mProcess->kill();
    }
}

void SuLspClient::handleReadyRead()
{
    if (!mProcess || mProtocolBroken)
    {
        return;
    }

    mParser.append(mProcess->readAllStandardOutput());
    const QList<QByteArray> messages = mParser.takeMessages();
    if (mParser.isBroken())
    {
        mProtocolBroken = true;
        emit processError(mParser.errorString());
        rejectPending(mParser.errorString());
        mProcess->kill();
        return;
    }

    for (const QByteArray& body : messages)
    {
        QJsonParseError parseError;
        const QJsonDocument document = QJsonDocument::fromJson(body, &parseError);
        if (parseError.error != QJsonParseError::NoError || !document.isObject())
        {
            mProtocolBroken = true;
            emit processError(QStringLiteral("The language server sent invalid JSON."));
            rejectPending(QStringLiteral("The language server sent invalid JSON."));
            mProcess->kill();
            return;
        }

        handleMessage(document.object());
    }
}

void SuLspClient::handleStandardError()
{
    if (!mProcess)
    {
        return;
    }

    mStderrBuffer.append(mProcess->readAllStandardError());
    if (mStderrBuffer.size() > MaximumStderrLineBytes)
    {
        mStderrBuffer = mStderrBuffer.right(MaximumStderrLineBytes);
    }

    for (;;)
    {
        const int newline = mStderrBuffer.indexOf('\n');
        if (newline < 0)
        {
            break;
        }

        const QByteArray line = mStderrBuffer.left(newline);
        mStderrBuffer.remove(0, newline + 1);
        emit stderrLine(QString::fromUtf8(line).trimmed());
    }
}

void SuLspClient::handleMessage(const QJsonObject& message)
{
    const QJsonValue id = message.value(QStringLiteral("id"));
    const QString method = message.value(QStringLiteral("method")).toString();

    if (!method.isEmpty())
    {
        const QJsonObject params = message.value(QStringLiteral("params")).toObject();
        if (!id.isUndefined() && !id.isNull())
        {
            emit serverRequest(id, method, params);
        }
        else
        {
            emit notification(method, params);
        }
        return;
    }

    bool ok = false;
    const qint64 numericId = id.toVariant().toLongLong(&ok);
    if (!ok)
    {
        return;
    }

    const quint64 token = static_cast<quint64>(numericId);
    if (!mPending.contains(token))
    {
        return;
    }

    mPending.remove(token);
    emit response(token, message.value(QStringLiteral("result")), message.value(QStringLiteral("error")).toObject());
}

void SuLspClient::rejectPending(const QString& reason)
{
    const QList<quint64> tokens = mPending.keys();
    mPending.clear();
    for (quint64 token : tokens)
    {
        emit requestFailed(token, reason);
    }
}

bool SuLspClient::writeMessage(const QJsonObject& message)
{
    if (!mProcess || mProcess->state() == QProcess::NotRunning)
    {
        return false;
    }

    const QByteArray body = QJsonDocument { message }.toJson(QJsonDocument::Compact);
    QByteArray frame;
    frame.append("Content-Length: ");
    frame.append(QByteArray::number(body.size()));
    frame.append("\r\n\r\n");
    frame.append(body);

    return mProcess->write(frame) == frame.size();
}

QT_END_NAMESPACE
