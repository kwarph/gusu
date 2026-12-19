// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <QString>
#include <QStringList>

#include <functional>

QT_BEGIN_NAMESPACE

/**
 * @class SuPathChangeSink
 * @brief The contract between a path-changing operation and the components that hold paths.
 *
 * @details The project tree performs filesystem operations but owns no editor; the editor
 * service tracks open files but performs no filesystem operations. This interface is the
 * boundary: an operation validates and changes the disk, then reports the change to the sink,
 * which remaps or closes what it holds. A removal is announced *before* the disk changes so the
 * sink can veto it (unsaved work), and again after it succeeded.
 *
 * @par Ordering
 * 1. `prepareRemoval(paths, done)` — the sink asks its owners; `done(false)` cancels the
 *    filesystem operation.
 * 2. the operation changes the disk;
 * 3. `pathsMoved(old, new)` or `pathsRemoved(paths)` — the sink catches up.
 *
 * All calls are synchronous on the GUI thread except the asynchronous answer of
 * `prepareRemoval()`, which must be called exactly once.
 *
 * @note Implemented by `SuEditorService`; a project-side operation never depends on editor
 * classes.
 */
class SuPathChangeSink
{
public:
    virtual ~SuPathChangeSink() = default;

    /// Asks the owners of @p paths to accept their removal. @p done is called exactly once;
    /// false cancels the filesystem operation. Dirty editors use a Discard/Cancel prompt (never
    /// Save) because the file is deleted immediately after approval.
    virtual void prepareRemoval(const QStringList& paths, std::function<void(bool)> done) = 0;

    /// @p oldPath moved to @p newPath on disk. @p oldPath may be a directory prefix.
    virtual void pathsMoved(const QString& oldPath, const QString& newPath) = 0;

    /// The paths were removed; drop what is still held for them.
    virtual void pathsRemoved(const QStringList& paths) = 0;
};

QT_END_NAMESPACE
