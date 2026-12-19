// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"

#include <QHash>
#include <QJsonObject>
#include <QList>
#include <QObject>
#include <QSet>
#include <QString>

QT_BEGIN_NAMESPACE

class SuDapClient;

/// One DAP thread.
struct SuDebugThread
{
    int id { 0 };
    QString name;
};

/// One frame of a thread's call stack.
struct SuDebugFrame
{
    int id { 0 };
    QString name;
    QString path;
    int line { 0 };
    int column { 0 };
};

/// One scope of the selected frame.
struct SuDebugScope
{
    QString name;
    /// The DAP `presentationHint`: `locals`, `arguments`, `globals`, `registers`, `returnValue`
    /// (empty when an adapter supplies none). The Variables view shows locals/arguments and the
    /// Registers view takes `registers`; globals are not mixed into the locals list.
    QString presentationHint;
    int variablesReference { 0 };
    bool expensive { false };
    /// The adapter's register scope, derived from the hint or the legacy "Registers" name. The
    /// Registers view filters on this flag and the Variables view hides those scopes, so both
    /// views share one scope list.
    bool registers { false };
};

/// One variable; a non-zero reference is an expandable child list.
struct SuDebugVariable
{
    QString name;
    QString value;
    QString type;
    int variablesReference { 0 };
};

/**
 * @class SuDebugSession
 * @brief The threads/frames/scopes/variable state of one stopped debuggee.
 *
 * @details The session turns DAP events into a small, UI-friendly model: on `stopped` it asks
 * for threads, then the selected thread's stack, then the selected frame's scopes. Stacks are
 * cached per thread so the Eclipse-style threads tree can expand any thread without losing the
 * selected one, while run control still uses one current thread. Variables are fetched lazily
 * per reference and cached until the next stop. Stale responses are dropped with a generation
 * counter. The session borrows the SuDapClient; SuDebugService owns both.
 *
 * The session owns raw values only; item-model projections live in the views
 * (`SuDebugModel`, `SuVariablesModel`).
 */
class GUSU_EXPORT SuDebugSession : public QObject
{
    Q_OBJECT
public:
    explicit SuDebugSession(SuDapClient* client, QObject* parent = nullptr);
    ~SuDebugSession() override;

    QList<SuDebugThread> threads() const;
    /// The frames of the current thread.
    QList<SuDebugFrame> frames() const;
    /// The cached frames of @p threadId; empty while they were never requested.
    QList<SuDebugFrame> framesForThread(int threadId) const;
    /// Whether @p threadId's stack was already fetched (an empty stack is still a result).
    bool hasFramesForThread(int threadId) const;
    QList<SuDebugScope> scopes() const;
    QList<SuDebugVariable> variables(int variablesReference) const;
    bool hasVariables(int variablesReference) const;

    /// True for a DAP type that names a pointer (`Entry *`, `MainWindow * const`).
    static bool isPointerType(const QString& type);
    /// True for a pointer or reference type; GDB DAP wraps both in one synthetic `value` child.
    static bool isIndirectType(const QString& type);
    /// The target type of a pointer/reference (`MainWindow * const` -> `MainWindow`,
    /// `const Entry &` -> `const Entry`). Returns @p type unchanged for a non-indirect type.
    static QString targetType(const QString& type);

    /// The synthetic `value` child of an expanded pointer/reference wrapper: the dereferenced
    /// target's name/value/type/reference. Empty when the reference was not dereferenced.
    SuDebugVariable dereferencedVariable(int variablesReference) const;

    int currentThreadId() const;
    int currentFrameId() const;
    bool isStopped() const;
    QString stopReason() const;

    void refreshThreads();
    void selectThread(int threadId);
    void selectFrame(int frameId);

    /// Fetches @p threadId's stack when it is not cached yet. The tree model calls this when a
    /// thread row is expanded; the result arrives through framesChanged().
    void requestFrames(int threadId);

    void requestVariables(int variablesReference);

    /// Run control, using the selected thread; the state changes on the next DAP event.
    bool resume();
    bool pause();
    bool stepOver();
    bool stepInto();
    bool stepOut();

    /// Sends a REPL evaluate for @p expression and reports through evaluated().
    void evaluate(const QString& expression);

signals:
    void stopped(const QString& reason);
    void continued();
    void threadsChanged();
    /// @p threadId's stack was fetched or cleared. Both the current thread and a lazily
    /// expanded one are reported so the tree can fill exactly that row.
    void framesChanged(int threadId);
    void scopesChanged();
    void variablesLoaded(int variablesReference, const QList<SuDebugVariable>& variables);
    void evaluated(const QString& expression, const QString& result, const QString& type, const QString& error);
    void errorOccurred(const QString& message);

private:
    void handleStopped(const QString& reason, const QJsonObject& body);
    void clearSelection();
    void clearCaches();
    void resetCaches();
    void bumpGeneration();
    void storeVariables(int variablesReference, const QList<SuDebugVariable>& variables, quint64 generation);

private:
    SuDapClient* mClient { nullptr };
    QList<SuDebugThread> mThreads;
    QHash<int, QList<SuDebugFrame>> mFramesByThread;
    QList<SuDebugScope> mScopes;
    QHash<int, QList<SuDebugVariable>> mVariables;
    /// DAP type of the variable that owns each variablesReference; used to detect GDB's
    /// synthetic "value" wrapper around a pointer/reference.
    QHash<int, QString> mReferenceTypes;
    /// The synthetic `value` metadata for each dereferenced pointer/reference reference.
    QHash<int, SuDebugVariable> mDereferenced;
    QSet<int> mPendingFrames;
    QSet<int> mPendingVariables;
    int mCurrentThread { 0 };
    int mCurrentFrame { -1 };
    bool mStopped { false };
    QString mStopReason;
    quint64 mGeneration { 0 };
};

QT_END_NAMESPACE
