// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"

#include <QCoreApplication>
#include <QObject>
#include <QString>
#include <QStringList>

#include <functional>

QT_BEGIN_NAMESPACE

class SuPathChangeSink;
class SuProjectIncludeSync;
class SuProjectResourceSink;

/**
 * @class SuProjectFileOperations
 * @brief The filesystem side of the project tree's rename, copy, move and remove commands.
 *
 * @details Kept out of SuProjectView so the operations, their validation and their
 * synchronization with open files can be tested without a widget or a dialog. The view owns
 * the dialogs, the confirmation and the tree refresh; this class changes the disk and reports
 * each change to its SuPathChangeSink (usually the editor service).
 *
 * @par Removal
 * remove() asks the sink first and touches the disk only when the sink agrees; it then reports
 * `pathsRemoved()` and calls back. A refused removal leaves the disk untouched.
 */
class GUSU_EXPORT SuProjectFileOperations : public QObject
{
    Q_DECLARE_TR_FUNCTIONS(SuProjectFileOperations)

public:
    explicit SuProjectFileOperations(SuPathChangeSink* sink = nullptr, QObject* parent = nullptr);

    void setPathChangeSink(SuPathChangeSink* sink);
    SuPathChangeSink* pathChangeSink() const;

    /**
     * @brief Installs the build-file synchronizer that follows the same operations.
     *
     * @details The path-change sink keeps the editors consistent; this second sink lets a
     * language plugin update a build file. It is optional and never vetoes an operation:
     * creation/move/removal are reported after the disk changed, and a build-file edit that
     * fails is the sink's problem to report. `pathsCreated`/`pathsRemoved` carry files only, so
     * a removed directory is expanded before it is deleted.
     */
    void setResourceSink(SuProjectResourceSink* sink);
    SuProjectResourceSink* resourceSink() const;

    /// Installs the language-specific include rewriter that follows header renames/moves.
    void setIncludeSync(SuProjectIncludeSync* sync);
    SuProjectIncludeSync* includeSync() const;

    /// Renames @p path inside its directory to @p newName, then reports the move to the sink.
    bool rename(const QString& path, const QString& newName, QString* error = nullptr);

    /// Copies @p source to @p target (recursively for a directory). No path is remapped: the
    /// copy is a new path and open files keep what they show.
    bool copy(const QString& source, const QString& target, QString* error = nullptr);

    /// Moves @p source to @p target, falling back to copy-then-remove across devices, then
    /// reports the move to the sink.
    bool move(const QString& source, const QString& target, QString* error = nullptr);

    /// Creates an empty file named @p name inside @p directory; refuses an invalid name or an
    /// existing path.
    bool createFile(const QString& directory, const QString& name, QString* error = nullptr);

    /// Creates the directory @p name inside @p directory; refuses an invalid name or an
    /// existing path.
    bool createDirectory(const QString& directory, const QString& name, QString* error = nullptr);

    /// Removes @p paths (never through a symlink): prepare with the sink, delete, report.
    /// @p done receives false when the sink vetoed the removal or a path could not be deleted;
    /// it is called exactly once.
    void remove(const QStringList& paths, std::function<void(bool)> done = {});

private:
    bool copyRecursively(const QString& source, const QString& target, QString* error);
    bool removeOne(const QString& path, QString* error);
    bool removeAll(const QStringList& paths, QString* error);

    SuPathChangeSink* mSink { nullptr };
    SuProjectResourceSink* mResourceSink { nullptr };
    SuProjectIncludeSync* mIncludeSync { nullptr };
};

QT_END_NAMESPACE
