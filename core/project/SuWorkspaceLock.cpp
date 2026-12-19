// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuWorkspaceLock.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QLockFile>

QT_BEGIN_NAMESPACE

class SuWorkspaceLockPrivate
{
public:
    explicit SuWorkspaceLockPrivate(const QString& workspacePath) :
        workspacePath { canonicalWorkspace(workspacePath) },
        lockFile { QDir { this->workspacePath }.filePath(QStringLiteral(".workspace/lock")) }
    {
    }

    static QString canonicalWorkspace(const QString& path)
    {
        const QFileInfo info { path };
        const QString canonical = info.canonicalFilePath();
        return canonical.isEmpty() ? QDir { path }.absolutePath() : canonical;
    }

    QString workspacePath;
    QLockFile lockFile;
    bool locked { false };
};

SuWorkspaceLock::SuWorkspaceLock(const QString& workspacePath) :
    impl { new SuWorkspaceLockPrivate { workspacePath } }
{
}

SuWorkspaceLock::~SuWorkspaceLock()
{
    delete impl;
}

bool SuWorkspaceLock::tryLock(QString* error)
{
    if (impl->locked)
    {
        if (error)
        {
            error->clear();
        }
        return true;
    }

    const QString metadataPath = QDir { impl->workspacePath }.filePath(QStringLiteral(".workspace"));
    if (!QDir {}.mkpath(metadataPath))
    {
        if (error)
        {
            *error =
                QCoreApplication::translate("SuWorkspaceLock", "Cannot create the workspace metadata directory: %1")
                    .arg(metadataPath);
        }
        return false;
    }

    if (impl->lockFile.tryLock(0))
    {
        impl->locked = true;
        if (error)
        {
            error->clear();
        }
        return true;
    }

    if (error)
    {
        if (impl->lockFile.error() == QLockFile::PermissionError)
        {
            *error = QCoreApplication::translate("SuWorkspaceLock", "Cannot create the workspace lock file: %1")
                         .arg(impl->lockFile.fileName());
        }
        else
        {
            qint64 pid = 0;
            QString hostName;
            QString applicationName;
            QFileInfo fileInfo(impl->workspacePath);

            if (impl->lockFile.getLockInfo(&pid, &hostName, &applicationName))
            {
                *error =
                    QCoreApplication::translate("SuWorkspaceLock", "The workspace '%1' is in use by %2 (PID %3 on %4).")
                        .arg(fileInfo.fileName(), applicationName, QString::number(pid), hostName);
            }
            else
            {
                *error = QCoreApplication::translate("SuWorkspaceLock",
                                                     "The workspace '%1' is already in use (lock file: %2).")
                             .arg(fileInfo.fileName(), impl->lockFile.fileName());
            }
        }
    }

    return false;
}

void SuWorkspaceLock::unlock()
{
    if (!impl->locked)
    {
        return;
    }

    impl->lockFile.unlock();
    impl->locked = false;
}

bool SuWorkspaceLock::isLocked() const
{
    return impl->locked;
}

QString SuWorkspaceLock::lockFilePath() const
{
    return impl->lockFile.fileName();
}

QString SuWorkspaceLock::workspacePath() const
{
    return impl->workspacePath;
}

QT_END_NAMESPACE
