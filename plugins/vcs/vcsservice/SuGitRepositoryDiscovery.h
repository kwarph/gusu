// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuVcsTypes.h"

#include <QHash>
#include <QList>
#include <QMetaType>
#include <QObject>
#include <QString>

QT_BEGIN_NAMESPACE

class SuGitRepositoryDiscoveryPrivate;

/**
 * @class SuGitRepositoryDiscovery
 * @brief Discovers the Git repositories that serve the opened projects.
 *
 * @details One run:
 * - resolves every seed with `git rev-parse --show-toplevel --absolute-git-dir
 *   --git-common-dir`, which also handles a project inside a repository and `.git` files of
 *   worktrees/submodules;
 * - adds initialized submodules with `git submodule status --recursive`;
 * - scans the project root with a bounded breadth-first search for one level of nested
 *   repositories that are not submodules;
 * - deduplicates by canonical worktree root and maps project names onto repositories.
 *
 * All commands go through SuGitCommand/SuProcessRunner. A missing repository is not an error;
 * a failed-to-start Git, a timeout or an unrelated non-zero exit is reported in
 * Result::error while any repositories discovered so far are still returned. The runner is
 * asynchronous; finished() is always emitted through the event loop.
 */
class SuGitRepositoryDiscovery : public QObject
{
    Q_OBJECT
public:
    struct Seed
    {
        QString projectName;
        QString location;
    };

    struct Result
    {
        QList<SuVcsRepository> repositories;
        /// Provider-private metadata for the watcher: repository root -> common Git directory.
        /// The public repository record intentionally carries only the per-worktree metadata dir.
        QHash<QString, QString> commonDirectories;
        QString error;
        bool canceled { false };
    };

    explicit SuGitRepositoryDiscovery(QObject* parent = nullptr);
    ~SuGitRepositoryDiscovery() override;

    /// Starts one discovery run. False means a run is already in progress.
    bool start(const QList<Seed>& seeds, const QString& gitExecutable = QStringLiteral("git"));

    /// Cancels the active run; finished() follows with canceled=true.
    void cancel();

    bool isRunning() const;

signals:
    void finished(const SuGitRepositoryDiscovery::Result& result);

private:
    SuGitRepositoryDiscoveryPrivate* impl;
};

Q_DECLARE_METATYPE(SuGitRepositoryDiscovery::Result)

QT_END_NAMESPACE
