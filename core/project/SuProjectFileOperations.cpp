// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuProjectFileOperations.h"

#include "SuPathChangeSink.h"
#include "SuProjectIncludeSync.h"
#include "SuProjectResourceSink.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QPointer>

QT_BEGIN_NAMESPACE

namespace
{
QString absolutePath(const QString& path)
{
    if (path.isEmpty())
    {
        return {};
    }

    return QDir::cleanPath(QFileInfo { path }.absoluteFilePath());
}

/// Every regular file under @p path (the path itself when it is a file). Symlinks are reported
/// as what they are and never followed, matching removeOne()'s rule.
QStringList collectFiles(const QString& path)
{
    QStringList files;
    const QFileInfo info { path };
    if (info.isSymLink() || info.isFile())
    {
        if (info.isFile())
        {
            files.append(info.absoluteFilePath());
        }
        return files;
    }
    if (!info.isDir())
    {
        return files;
    }
    const QFileInfoList entries =
        QDir { path }.entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden, QDir::Name);
    for (const QFileInfo& entry : entries)
    {
        files.append(collectFiles(entry.absoluteFilePath()));
    }
    return files;
}

void removePath(const QString& path)
{
    const QFileInfo info { path };
    if (info.isSymLink() || info.isFile())
    {
        QFile::remove(path);
    }
    else if (info.isDir())
    {
        QDir { path }.removeRecursively();
    }
}
} // namespace

SuProjectFileOperations::SuProjectFileOperations(SuPathChangeSink* sink, QObject* parent) :
    QObject { parent }, mSink { sink }
{
}

void SuProjectFileOperations::setPathChangeSink(SuPathChangeSink* sink)
{
    mSink = sink;
}

SuPathChangeSink* SuProjectFileOperations::pathChangeSink() const
{
    return mSink;
}

void SuProjectFileOperations::setResourceSink(SuProjectResourceSink* sink)
{
    mResourceSink = sink;
}

SuProjectResourceSink* SuProjectFileOperations::resourceSink() const
{
    return mResourceSink;
}

void SuProjectFileOperations::setIncludeSync(SuProjectIncludeSync* sync)
{
    mIncludeSync = sync;
}

SuProjectIncludeSync* SuProjectFileOperations::includeSync() const
{
    return mIncludeSync;
}

bool SuProjectFileOperations::rename(const QString& path, const QString& newName, QString* error)
{
    const QString source = absolutePath(path);
    const QString name = newName.trimmed();
    if (source.isEmpty() || name.isEmpty())
    {
        if (error)
        {
            *error = tr("A name is required.");
        }
        return false;
    }

    if (name == QLatin1String(".") || name == QLatin1String("..") || name.contains(QLatin1Char('/')) ||
        name.contains(QLatin1Char('\\')))
    {
        if (error)
        {
            *error = tr("The name is not valid.");
        }
        return false;
    }

    const QFileInfo info { source };
    if (!info.exists() || !QFileInfo { info.absolutePath() }.isWritable())
    {
        if (error)
        {
            *error = tr("The item cannot be renamed.");
        }
        return false;
    }

    const QString target = QDir { info.absolutePath() }.filePath(name);
    if (QFileInfo::exists(target))
    {
        if (error)
        {
            *error = tr("'%1' already exists.").arg(target);
        }
        return false;
    }

    if (!QDir { info.absolutePath() }.rename(info.fileName(), name))
    {
        if (error)
        {
            *error = tr("The item could not be renamed.");
        }
        return false;
    }

    if (mSink)
    {
        mSink->pathsMoved(source, target);
    }
    if (mResourceSink)
    {
        mResourceSink->pathsMoved(source, target);
    }
    if (mIncludeSync)
    {
        mIncludeSync->pathsMoved(source, target);
    }
    return true;
}

bool SuProjectFileOperations::copy(const QString& source, const QString& target, QString* error)
{
    const QString from = absolutePath(source);
    const QString to = absolutePath(target);
    if (QFileInfo::exists(to))
    {
        if (error)
        {
            *error = tr("'%1' already exists.").arg(to);
        }
        return false;
    }
    if (!copyRecursively(from, to, error))
    {
        // A failed recursive copy may have created the target directory and some children.
        // Remove that partial result so a retry can start cleanly; an existing target was
        // rejected above, so nothing that belonged to the caller is touched here.
        removePath(to);
        return false;
    }
    if (mResourceSink)
    {
        mResourceSink->pathsCreated(collectFiles(to));
    }
    return true;
}

bool SuProjectFileOperations::copyRecursively(const QString& source, const QString& target, QString* error)
{
    const QFileInfo info { source };
    if (!info.exists())
    {
        if (error)
        {
            *error = tr("'%1' does not exist.").arg(source);
        }
        return false;
    }

    if (QFileInfo::exists(target))
    {
        if (error)
        {
            *error = tr("'%1' already exists.").arg(target);
        }
        return false;
    }

    // Directories are recreated and walked; a symlink is copied as the link target's content,
    // never followed into a cycle.
    if (info.isDir() && !info.isSymLink())
    {
        if (!QDir {}.mkpath(target))
        {
            if (error)
            {
                *error = tr("Cannot create directory '%1'.").arg(target);
            }
            return false;
        }

        bool ok = true;
        const QFileInfoList entries = QDir { source }.entryInfoList(
            QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden, QDir::DirsFirst | QDir::Name);
        for (const QFileInfo& entry : entries)
        {
            if (!copyRecursively(entry.absoluteFilePath(), QDir { target }.filePath(entry.fileName()), error))
            {
                ok = false;
            }
        }
        return ok;
    }

    if (!QFile::copy(source, target))
    {
        if (error)
        {
            *error = tr("Cannot copy '%1' to '%2'.").arg(source, target);
        }
        return false;
    }
    return true;
}

bool SuProjectFileOperations::move(const QString& source, const QString& target, QString* error)
{
    const QString from = absolutePath(source);
    const QString to = absolutePath(target);
    if (from.isEmpty() || to.isEmpty())
    {
        if (error)
        {
            *error = tr("A source and a target are required.");
        }
        return false;
    }

    if (from == to)
    {
        return true;
    }

    if (!QFileInfo::exists(from))
    {
        if (error)
        {
            *error = tr("'%1' does not exist.").arg(from);
        }
        return false;
    }

    if (QFileInfo::exists(to))
    {
        if (error)
        {
            *error = tr("'%1' already exists.").arg(to);
        }
        return false;
    }

    if (QFile::rename(from, to))
    {
        if (mSink)
        {
            mSink->pathsMoved(from, to);
        }
        if (mResourceSink)
        {
            mResourceSink->pathsMoved(from, to);
        }
        if (mIncludeSync)
        {
            mIncludeSync->pathsMoved(from, to);
        }
        return true;
    }

    // Cross-device or otherwise unrenameable: copy first, remove the source only after a
    // complete copy.
    const QStringList sourceFiles = collectFiles(from);
    QString copyError;
    if (!copyRecursively(from, to, &copyError))
    {
        removePath(to);
        if (error)
        {
            *error = copyError;
        }
        return false;
    }

    QString removeError;
    if (!removeOne(from, &removeError))
    {
        // Keep the target only if the source was partially removed; it is then the recovery
        // copy. If every source file is still present, roll back the duplicate target.
        bool partial = !QFileInfo::exists(from);
        for (const QString& file : sourceFiles)
        {
            if (!QFileInfo::exists(file))
            {
                partial = true;
                break;
            }
        }
        if (!partial)
        {
            removePath(to);
        }
        if (error)
        {
            *error = partial ?
                         tr("Copied to '%1', but could only partially remove '%2': %3. The target is "
                            "kept as a recovery copy.")
                             .arg(to, from, removeError) :
                         tr("Cannot remove '%1' after copying to '%2': %3")
                             .arg(from, to, removeError);
        }
        return false;
    }

    if (mSink)
    {
        mSink->pathsMoved(from, to);
    }
    if (mResourceSink)
    {
        mResourceSink->pathsMoved(from, to);
    }
    if (mIncludeSync)
    {
        mIncludeSync->pathsMoved(from, to);
    }
    return true;
}

bool SuProjectFileOperations::createFile(const QString& directory, const QString& name, QString* error)
{
    const QString target = absolutePath(QDir { absolutePath(directory) }.filePath(name.trimmed()));
    const QString trimmed = name.trimmed();
    if (trimmed.isEmpty() || trimmed == QLatin1String(".") || trimmed == QLatin1String("..") ||
        trimmed.contains(QLatin1Char('/')) || trimmed.contains(QLatin1Char('\\')))
    {
        if (error)
        {
            *error = tr("The name is not valid.");
        }
        return false;
    }

    if (!QFileInfo { absolutePath(directory) }.isDir())
    {
        if (error)
        {
            *error = tr("'%1' is not a directory.").arg(directory);
        }
        return false;
    }

    if (QFileInfo::exists(target))
    {
        if (error)
        {
            *error = tr("'%1' already exists.").arg(target);
        }
        return false;
    }

    QFile file { target };
    if (!file.open(QIODevice::WriteOnly))
    {
        if (error)
        {
            *error = tr("Cannot create '%1': %2").arg(target, file.errorString());
        }
        return false;
    }
    file.close();

    if (mResourceSink)
    {
        mResourceSink->pathsCreated({ target });
    }
    return true;
}

bool SuProjectFileOperations::createDirectory(const QString& directory, const QString& name, QString* error)
{
    const QString trimmed = name.trimmed();
    if (trimmed.isEmpty() || trimmed == QLatin1String(".") || trimmed == QLatin1String("..") ||
        trimmed.contains(QLatin1Char('/')) || trimmed.contains(QLatin1Char('\\')))
    {
        if (error)
        {
            *error = tr("The name is not valid.");
        }
        return false;
    }

    const QString parent = absolutePath(directory);
    if (!QFileInfo { parent }.isDir())
    {
        if (error)
        {
            *error = tr("'%1' is not a directory.").arg(directory);
        }
        return false;
    }

    const QString target = QDir { parent }.filePath(trimmed);
    if (QFileInfo::exists(target))
    {
        if (error)
        {
            *error = tr("'%1' already exists.").arg(target);
        }
        return false;
    }

    if (!QDir {}.mkpath(target))
    {
        if (error)
        {
            *error = tr("Cannot create directory '%1'.").arg(target);
        }
        return false;
    }

    return true;
}

void SuProjectFileOperations::remove(const QStringList& paths, std::function<void(bool)> done)
{
    QStringList targets;
    for (const QString& path : paths)
    {
        const QString absolute = absolutePath(path);
        if (!absolute.isEmpty() && !targets.contains(absolute))
        {
            targets.append(absolute);
        }
    }

    if (targets.isEmpty())
    {
        if (done)
        {
            done(true);
        }
        return;
    }

    // A removed directory is expanded now, while its files still exist: the build-file
    // synchronizer needs the file paths, not the directory it is about to lose.
    QStringList removedFiles;
    QStringList existingTargets;
    for (const QString& target : targets)
    {
        if (QFileInfo::exists(target))
        {
            existingTargets.append(target);
        }
        removedFiles.append(collectFiles(target));
    }

    const auto perform = [guard = QPointer<SuProjectFileOperations> { this }, targets, existingTargets, removedFiles,
                          done]()
    {
        if (!guard)
        {
            if (done)
            {
                done(false);
            }
            return;
        }

        QString error;
        const bool success = guard->removeAll(targets, &error);
        QStringList removedTargets;
        for (const QString& target : existingTargets)
        {
            if (!QFileInfo::exists(target))
            {
                removedTargets.append(target);
            }
        }
        QStringList removedFilePaths;
        for (const QString& file : removedFiles)
        {
            if (!QFileInfo::exists(file))
            {
                removedFilePaths.append(file);
            }
        }
        if (guard->mSink && !removedTargets.isEmpty())
        {
            guard->mSink->pathsRemoved(removedTargets);
        }
        if (guard->mResourceSink && !removedFilePaths.isEmpty())
        {
            guard->mResourceSink->pathsRemoved(removedFilePaths);
        }

        if (done)
        {
            done(success);
        }
    };

    if (mSink)
    {
        mSink->prepareRemoval(targets, [perform, done](bool allowed)
        {
            if (allowed)
            {
                perform();
            }
            else if (done)
            {
                done(false);
            }
        });
        return;
    }

    perform();
}

bool SuProjectFileOperations::removeOne(const QString& path, QString* error)
{
    const QFileInfo info { path };
    if (!info.exists())
    {
        return true;
    }

    // Never recurse through a symlink: deleting the link must not delete its target.
    if (info.isSymLink() || info.isFile())
    {
        if (!QFile::remove(path))
        {
            if (error)
            {
                *error = tr("Cannot remove '%1'.").arg(path);
            }
            return false;
        }
        return true;
    }

    if (info.isDir())
    {
        if (!QDir { path }.removeRecursively())
        {
            if (error)
            {
                *error = tr("Cannot remove directory '%1'.").arg(path);
            }
            return false;
        }
        return true;
    }

    return true;
}

bool SuProjectFileOperations::removeAll(const QStringList& paths, QString* error)
{
    bool success = true;
    for (const QString& path : paths)
    {
        if (!removeOne(path, error))
        {
            success = false;
        }
    }
    return success;
}

QT_END_NAMESPACE
