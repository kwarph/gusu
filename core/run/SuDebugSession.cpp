// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuDebugSession.h"

#include "SuDapClient.h"

#include <QJsonArray>
#include <QJsonObject>

namespace
{
QList<SuDebugFrame> parseFrames(const QJsonObject& body)
{
    QList<SuDebugFrame> frames;
    for (const QJsonValue& value : body.value(QStringLiteral("stackFrames")).toArray())
    {
        const QJsonObject object = value.toObject();
        SuDebugFrame frame;
        frame.id = object.value(QStringLiteral("id")).toInt();
        frame.name = object.value(QStringLiteral("name")).toString();
        const QJsonObject source = object.value(QStringLiteral("source")).toObject();
        frame.path = source.value(QStringLiteral("path")).toString();
        frame.line = object.value(QStringLiteral("line")).toInt();
        frame.column = object.value(QStringLiteral("column")).toInt();
        if (frame.id >= 0)
        {
            frames.append(frame);
        }
    }
    return frames;
}

QList<SuDebugVariable> parseVariables(const QJsonObject& body)
{
    QList<SuDebugVariable> variables;
    for (const QJsonValue& value : body.value(QStringLiteral("variables")).toArray())
    {
        const QJsonObject object = value.toObject();
        SuDebugVariable variable;
        variable.name = object.value(QStringLiteral("name")).toString();
        variable.value = object.value(QStringLiteral("value")).toString();
        variable.type = object.value(QStringLiteral("type")).toString();
        variable.variablesReference = object.value(QStringLiteral("variablesReference")).toInt();
        variables.append(variable);
    }
    return variables;
}

bool isRegisterScope(const QString& name)
{
    return name.contains(QLatin1String("register"), Qt::CaseInsensitive);
}

QString withoutTrailingQualifiers(QString type)
{
    type = type.trimmed();
    while (true)
    {
        if (type.endsWith(QLatin1String("const")))
        {
            type.chop(5);
        }
        else if (type.endsWith(QLatin1String("volatile")))
        {
            type.chop(8);
        }
        else
        {
            break;
        }
        type = type.trimmed();
    }
    return type;
}
} // namespace

QT_BEGIN_NAMESPACE

bool SuDebugSession::isPointerType(const QString& type)
{
    return withoutTrailingQualifiers(type).endsWith(QLatin1Char('*'));
}

bool SuDebugSession::isIndirectType(const QString& type)
{
    const QString normalized = withoutTrailingQualifiers(type);
    return normalized.endsWith(QLatin1Char('*')) || normalized.endsWith(QLatin1Char('&'));
}

QString SuDebugSession::targetType(const QString& type)
{
    QString normalized = withoutTrailingQualifiers(type);
    if (!normalized.endsWith(QLatin1Char('*')) && !normalized.endsWith(QLatin1Char('&')))
    {
        return type;
    }
    normalized.chop(1);
    return normalized.trimmed();
}

SuDebugVariable SuDebugSession::dereferencedVariable(int variablesReference) const
{
    return mDereferenced.value(variablesReference);
}

SuDebugSession::SuDebugSession(SuDapClient* client, QObject* parent) :
    QObject { parent }, mClient(client)
{
    if (!mClient)
    {
        return;
    }
    connect(mClient, &SuDapClient::stopped, this, [this](const QString& reason, const QJsonObject& body)
    {
        handleStopped(reason, body);
    });
    connect(mClient, &SuDapClient::continued, this, [this](const QJsonObject&)
    {
        clearSelection();
        emit continued();
    });
    connect(mClient, &SuDapClient::sessionEnded, this, [this](int, bool)
    {
        clearSelection();
    });
}

SuDebugSession::~SuDebugSession() = default;

QList<SuDebugThread> SuDebugSession::threads() const
{
    return mThreads;
}

QList<SuDebugFrame> SuDebugSession::frames() const
{
    return mFramesByThread.value(mCurrentThread);
}

QList<SuDebugFrame> SuDebugSession::framesForThread(int threadId) const
{
    return mFramesByThread.value(threadId);
}

bool SuDebugSession::hasFramesForThread(int threadId) const
{
    return mFramesByThread.contains(threadId);
}

QList<SuDebugScope> SuDebugSession::scopes() const
{
    return mScopes;
}

QList<SuDebugVariable> SuDebugSession::variables(int variablesReference) const
{
    return mVariables.value(variablesReference);
}

bool SuDebugSession::hasVariables(int variablesReference) const
{
    return mVariables.contains(variablesReference);
}

int SuDebugSession::currentThreadId() const
{
    return mCurrentThread;
}

int SuDebugSession::currentFrameId() const
{
    return mCurrentFrame;
}

bool SuDebugSession::isStopped() const
{
    return mStopped;
}

QString SuDebugSession::stopReason() const
{
    return mStopReason;
}

void SuDebugSession::handleStopped(const QString& reason, const QJsonObject& body)
{
    mStopped = true;
    mStopReason = reason;
    bumpGeneration();
    clearCaches();

    const int threadId = body.value(QStringLiteral("threadId")).toInt();
    if (threadId > 0)
    {
        mCurrentThread = threadId;
    }
    emit stopped(reason);
    emit threadsChanged();
    emit framesChanged(mCurrentThread);
    emit scopesChanged();
    refreshThreads();
}

void SuDebugSession::clearCaches()
{
    mThreads.clear();
    mFramesByThread.clear();
    mScopes.clear();
    mVariables.clear();
    mReferenceTypes.clear();
    mDereferenced.clear();
    mPendingFrames.clear();
    mPendingVariables.clear();
    mCurrentThread = 0;
    mCurrentFrame = -1;
}

void SuDebugSession::resetCaches()
{
    clearCaches();
    emit threadsChanged();
    emit framesChanged(0);
    emit scopesChanged();
}

void SuDebugSession::refreshThreads()
{
    if (!mClient)
    {
        return;
    }
    const quint64 generation = mGeneration;
    mClient->sendRequest(QStringLiteral("threads"), {},
                         [this, generation](bool success, const QJsonObject& body, const QString& message)
    {
        if (generation != mGeneration)
        {
            return;
        }
        if (!success)
        {
            emit errorOccurred(message);
            return;
        }
        QList<SuDebugThread> threads;
        for (const QJsonValue& value : body.value(QStringLiteral("threads")).toArray())
        {
            const QJsonObject object = value.toObject();
            SuDebugThread thread;
            thread.id = object.value(QStringLiteral("id")).toInt();
            thread.name = object.value(QStringLiteral("name")).toString();
            if (thread.id > 0)
            {
                threads.append(thread);
            }
        }
        mThreads = threads;
        emit threadsChanged();

        if (mThreads.isEmpty())
        {
            mFramesByThread.clear();
            mScopes.clear();
            mVariables.clear();
            mReferenceTypes.clear();
            mDereferenced.clear();
            mCurrentThread = 0;
            mCurrentFrame = -1;
            emit framesChanged(0);
            emit scopesChanged();
            return;
        }

        int selected = mCurrentThread;
        bool found = false;
        for (const SuDebugThread& thread : std::as_const(mThreads))
        {
            if (thread.id == selected)
            {
                found = true;
                break;
            }
        }
        selectThread(found ? selected : mThreads.first().id);
    });
}

void SuDebugSession::selectThread(int threadId)
{
    if (!mClient || threadId <= 0)
    {
        return;
    }
    mCurrentThread = threadId;
    mCurrentFrame = -1;
    mScopes.clear();
    mVariables.clear();
    mReferenceTypes.clear();
    mDereferenced.clear();
    emit scopesChanged();

    if (mFramesByThread.contains(threadId))
    {
        const QList<SuDebugFrame> frames = mFramesByThread.value(threadId);
        emit framesChanged(threadId);
        if (!frames.isEmpty())
        {
            selectFrame(frames.first().id);
        }
        return;
    }
    requestFrames(threadId);
}

void SuDebugSession::requestFrames(int threadId)
{
    if (!mClient || threadId <= 0)
    {
        return;
    }
    if (mFramesByThread.contains(threadId))
    {
        emit framesChanged(threadId);
        return;
    }
    if (mPendingFrames.contains(threadId))
    {
        return;
    }
    mPendingFrames.insert(threadId);

    const quint64 generation = mGeneration;
    QJsonObject arguments;
    arguments.insert(QStringLiteral("threadId"), threadId);
    arguments.insert(QStringLiteral("startFrame"), 0);
    arguments.insert(QStringLiteral("levels"), 20);
    mClient->sendRequest(QStringLiteral("stackTrace"), arguments,
                         [this, generation, threadId](bool success, const QJsonObject& body, const QString& message)
    {
        mPendingFrames.remove(threadId);
        if (generation != mGeneration)
        {
            return;
        }
        if (!success)
        {
            emit errorOccurred(message);
            return;
        }
        const QList<SuDebugFrame> frames = parseFrames(body);
        mFramesByThread.insert(threadId, frames);
        emit framesChanged(threadId);
        if (threadId == mCurrentThread && mCurrentFrame < 0 && !frames.isEmpty())
        {
            selectFrame(frames.first().id);
        }
    });
}

void SuDebugSession::selectFrame(int frameId)
{
    if (!mClient || frameId < 0)
    {
        return;
    }

    // A frame can belong to a thread other than the current one (the tree lets the user pick
    // any expanded frame). Run control and scopes follow the frame's thread.
    for (auto it = mFramesByThread.cbegin(); it != mFramesByThread.cend(); ++it)
    {
        for (const SuDebugFrame& frame : it.value())
        {
            if (frame.id == frameId)
            {
                mCurrentThread = it.key();
                break;
            }
        }
    }

    mCurrentFrame = frameId;
    mScopes.clear();
    mVariables.clear();
    mReferenceTypes.clear();
    mDereferenced.clear();
    emit scopesChanged();

    const quint64 generation = mGeneration;
    QJsonObject arguments;
    arguments.insert(QStringLiteral("frameId"), frameId);
    mClient->sendRequest(QStringLiteral("scopes"), arguments,
                         [this, generation, frameId](bool success, const QJsonObject& body, const QString& message)
    {
        if (generation != mGeneration || frameId != mCurrentFrame)
        {
            return;
        }
        if (!success)
        {
            emit errorOccurred(message);
            return;
        }
        QList<SuDebugScope> scopes;
        for (const QJsonValue& value : body.value(QStringLiteral("scopes")).toArray())
        {
            const QJsonObject object = value.toObject();
            SuDebugScope scope;
            scope.name = object.value(QStringLiteral("name")).toString();
            scope.presentationHint = object.value(QStringLiteral("presentationHint")).toString();
            scope.variablesReference = object.value(QStringLiteral("variablesReference")).toInt();
            scope.expensive = object.value(QStringLiteral("expensive")).toBool();
            scope.registers = scope.presentationHint.compare(QLatin1String("registers"), Qt::CaseInsensitive) == 0 ||
                              isRegisterScope(scope.name);
            if (scope.variablesReference > 0)
            {
                scopes.append(scope);
            }
        }
        mScopes = scopes;
        emit scopesChanged();
    });
}

void SuDebugSession::requestVariables(int variablesReference)
{
    if (!mClient || variablesReference <= 0)
    {
        return;
    }
    if (mVariables.contains(variablesReference))
    {
        emit variablesLoaded(variablesReference, mVariables.value(variablesReference));
        return;
    }
    if (mPendingVariables.contains(variablesReference))
    {
        return;
    }
    mPendingVariables.insert(variablesReference);

    const quint64 generation = mGeneration;
    QJsonObject arguments;
    arguments.insert(QStringLiteral("variablesReference"), variablesReference);
    mClient->sendRequest(
        QStringLiteral("variables"), arguments,
        [this, generation, variablesReference](bool success, const QJsonObject& body, const QString& message)
    {
        if (generation != mGeneration)
        {
            mPendingVariables.remove(variablesReference);
            return;
        }
        if (!success)
        {
            mPendingVariables.remove(variablesReference);
            emit errorOccurred(message);
            return;
        }
        storeVariables(variablesReference, parseVariables(body), generation);
    });
}

void SuDebugSession::storeVariables(int variablesReference,
                                    const QList<SuDebugVariable>& variables,
                                    quint64 generation)
{
    for (const SuDebugVariable& variable : variables)
    {
        if (variable.variablesReference > 0)
        {
            mReferenceTypes.insert(variable.variablesReference, variable.type);
        }
    }

    // GDB DAP exposes a pointer or reference as one synthetic child named "value" whose type is
    // the target (for example `const Entry &` -> `const Entry`). The Variables view shows the
    // target's fields directly, so replace that wrapper with the referenced variables; the row
    // is named `*this`/`*ptr` by the model. Pointers and references share this path.
    const bool isIndirect = isIndirectType(mReferenceTypes.value(variablesReference));
    if (isIndirect && variables.size() == 1 && variables.first().name == QStringLiteral("value") &&
        variables.first().variablesReference > 0)
    {
        const int referenced = variables.first().variablesReference;
        mDereferenced.insert(variablesReference, variables.first());
        if (mVariables.contains(referenced))
        {
            const QList<SuDebugVariable> referencedVariables = mVariables.value(referenced);
            mVariables.insert(variablesReference, referencedVariables);
            mPendingVariables.remove(variablesReference);
            emit variablesLoaded(variablesReference, referencedVariables);
            return;
        }

        // Keep the parent pending until the referenced object's fields arrive; otherwise a
        // second expand would start another request for the same transparent wrapper.
        QJsonObject referencedArguments;
        referencedArguments.insert(QStringLiteral("variablesReference"), referenced);
        mClient->sendRequest(
            QStringLiteral("variables"), referencedArguments,
            [this, generation, variablesReference, referenced, variables](bool success, const QJsonObject& body,
                                                                         const QString& message)
        {
            mPendingVariables.remove(variablesReference);
            if (generation != mGeneration)
            {
                return;
            }
            if (!success)
            {
                // Show the synthetic row instead of losing the branch.
                mVariables.insert(variablesReference, variables);
                emit errorOccurred(message);
                emit variablesLoaded(variablesReference, variables);
                return;
            }

            const QList<SuDebugVariable> referencedVariables = parseVariables(body);
            for (const SuDebugVariable& variable : referencedVariables)
            {
                if (variable.variablesReference > 0)
                {
                    mReferenceTypes.insert(variable.variablesReference, variable.type);
                }
            }
            mVariables.insert(referenced, referencedVariables);
            mVariables.insert(variablesReference, referencedVariables);
            emit variablesLoaded(variablesReference, referencedVariables);
        });
        return;
    }

    mVariables.insert(variablesReference, variables);
    mPendingVariables.remove(variablesReference);
    emit variablesLoaded(variablesReference, variables);
}

bool SuDebugSession::resume()
{
    return mClient && mClient->continueExecution(mCurrentThread);
}

bool SuDebugSession::pause()
{
    return mClient && mClient->pauseExecution(mCurrentThread);
}

bool SuDebugSession::stepOver()
{
    return mClient && mClient->stepOver(mCurrentThread);
}

bool SuDebugSession::stepInto()
{
    return mClient && mClient->stepInto(mCurrentThread);
}

bool SuDebugSession::stepOut()
{
    return mClient && mClient->stepOut(mCurrentThread);
}

void SuDebugSession::evaluate(const QString& expression)
{
    if (!mClient || expression.isEmpty())
    {
        return;
    }
    const quint64 generation = mGeneration;
    const int frameId = mStopped && mCurrentFrame >= 0 ? mCurrentFrame : -1;
    mClient->evaluate(expression, frameId, mClient->evaluateContext(),
                      [this, generation, expression](bool success, const QJsonObject& body, const QString& message)
    {
        if (generation != mGeneration)
        {
            return;
        }
        if (!success)
        {
            emit evaluated(expression, {}, {}, message.isEmpty() ? tr("Evaluation failed.") : message);
            return;
        }
        emit evaluated(expression, body.value(QStringLiteral("result")).toString(),
                       body.value(QStringLiteral("type")).toString(), {});
    });
}

void SuDebugSession::clearSelection()
{
    mStopped = false;
    mStopReason.clear();
    mCurrentThread = 0;
    mCurrentFrame = -1;
    bumpGeneration();
    resetCaches();
}

void SuDebugSession::bumpGeneration()
{
    ++mGeneration;
}

QT_END_NAMESPACE
