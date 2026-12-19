// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"

#include <QString>

QT_BEGIN_NAMESPACE

class SuWorkspaceLockPrivate;

/**
 * @class SuWorkspaceLock
 * @brief The process-wide lock that keeps a second gusu out of one workspace.
 *
 * @details The lock is a QLockFile at <tt><workspace>/.workspace/lock</tt>. It records the
 * process id, host name and application name, so a crashed process does not block the next
 * start: QLockFile treats a lock whose process is gone as stale and takes it over. The lock
 * is held for the lifetime of this object and released by the destructor. SuWorkbench
 * acquires the process lock in setConfigDirectory(), before QcwSettings is installed; the
 * workspace dialog also probes and then transfers a lock when the user accepts.
 *
 * A lock failure reports the current owner through getLockInfo() so the caller can offer
 * another workspace. The class is not thread-safe and must be used from the GUI thread.
 */
class GUSU_EXPORT SuWorkspaceLock
{
public:
    explicit SuWorkspaceLock(const QString& workspacePath);
    ~SuWorkspaceLock();

    SuWorkspaceLock(const SuWorkspaceLock&) = delete;
    SuWorkspaceLock& operator=(const SuWorkspaceLock&) = delete;

    /// Takes the lock; on failure @p error explains the owner or the I/O problem.
    bool tryLock(QString* error = nullptr);

    /// Releases the lock; safe to call more than once.
    void unlock();

    bool isLocked() const;

    /// The lock file, whether or not it exists right now.
    QString lockFilePath() const;

    /// The canonical workspace directory this lock belongs to.
    QString workspacePath() const;

private:
    SuWorkspaceLockPrivate* impl;
};

QT_END_NAMESPACE
