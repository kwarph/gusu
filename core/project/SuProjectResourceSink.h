// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <QString>
#include <QStringList>

QT_BEGIN_NAMESPACE

/**
 * @class SuProjectResourceSink
 * @brief The contract between the project tree's filesystem operations and a build-file
 *        synchronizer.
 *
 * @details SuPathChangeSink already carries rename/remove to the components that hold paths
 * (the editor service). This second sink carries the same events, plus creation, to a component
 * that owns build configuration text — the CMake synchronizer in the CMake language plugin.
 * `core/project` only knows this interface, so no build-system policy lives in core.
 *
 * @par Ordering
 * The operation changes the disk first and reports afterwards. `pathsCreated` and
 * `pathsRemoved` carry files, not directories: a removed directory is expanded before it is
 * deleted, so the synchronizer still knows which files it contained. `pathsMoved` keeps the
 * file-or-directory pair because a directory rename also renames an `add_subdirectory` entry.
 *
 * @note All calls are synchronous on the GUI thread, and a sink never vetoes an operation: a
 * build-file edit that fails is reported, not rolled back.
 */
class SuProjectResourceSink
{
public:
    virtual ~SuProjectResourceSink() = default;

    /// The files @p paths were created (or copied) on disk.
    virtual void pathsCreated(const QStringList& paths) = 0;

    /// @p oldPath (a file or a directory) moved to @p newPath on disk.
    virtual void pathsMoved(const QString& oldPath, const QString& newPath) = 0;

    /// The files @p paths were removed; a directory was expanded before it was deleted.
    virtual void pathsRemoved(const QStringList& paths) = 0;
};

QT_END_NAMESPACE
