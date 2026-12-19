// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <QLatin1String>

QT_BEGIN_NAMESPACE

/**
 * @struct SuVcsActionIds
 * @brief Stable ids for the Vcs menu commands.
 */
struct SuVcsActionIds
{
    /// The window-level Vcs menu target, registered under this key.
    static constexpr QLatin1String VcsMenu { "gusu/Vcs" };

    /// Reveals the Changes panel of the current perspective.
    static constexpr QLatin1String ShowChanges { "gusu/Vcs/showChanges" };

    /// Opens the comparison appropriate for the current file.
    static constexpr QLatin1String DiffFile { "gusu/Vcs/diffFile" };

    /// Opens the current file's commit history.
    static constexpr QLatin1String LogFile { "gusu/Vcs/logFile" };

    /// Opens the repository-wide history (HEAD) of the current context.
    static constexpr QLatin1String RepositoryHistory { "gusu/Vcs/repositoryHistory" };

    /// Opens the commit dialog for HEAD with --amend (message pre-filled).
    static constexpr QLatin1String AmendCommit { "gusu/Vcs/amendCommit" };

    /// Switches the working tree to a local branch.
    static constexpr QLatin1String SwitchBranch { "gusu/Vcs/switchBranch" };

    /// Creates a local branch at HEAD and checks it out.
    static constexpr QLatin1String NewBranch { "gusu/Vcs/newBranch" };

    /// Annotates the current file with per-line commit information.
    static constexpr QLatin1String AnnotateFile { "gusu/Vcs/annotateFile" };

    /// Stages the current file.
    static constexpr QLatin1String StageFile { "gusu/Vcs/stageFile" };

    /// Unstages the current file.
    static constexpr QLatin1String UnstageFile { "gusu/Vcs/unstageFile" };

    /// Discards the current file's staged and working-tree changes (confirmed).
    static constexpr QLatin1String RevertFile { "gusu/Vcs/revertFile" };

    // --- Repository-level commands (V5) -------------------------------------------------

    /// Fetches the remote-tracking refs.
    static constexpr QLatin1String Fetch { "gusu/Vcs/fetch" };

    /// Fast-forwards the current branch from its upstream.
    static constexpr QLatin1String Pull { "gusu/Vcs/pull" };

    /// Pushes the current branch to its upstream.
    static constexpr QLatin1String Push { "gusu/Vcs/push" };

    /// Merges a chosen branch into the current branch.
    static constexpr QLatin1String MergeBranch { "gusu/Vcs/mergeBranch" };

    /// Rebases the current branch onto a chosen branch.
    static constexpr QLatin1String RebaseOnto { "gusu/Vcs/rebaseOnto" };

    /// Continues an in-progress rebase after the conflicts were resolved and staged.
    static constexpr QLatin1String ContinueRebase { "gusu/Vcs/continueRebase" };

    /// Skips the commit a rebase stopped on.
    static constexpr QLatin1String SkipRebase { "gusu/Vcs/skipRebase" };

    /// Aborts an in-progress rebase.
    static constexpr QLatin1String AbortRebase { "gusu/Vcs/abortRebase" };

    /// Aborts an in-progress merge.
    static constexpr QLatin1String AbortMerge { "gusu/Vcs/abortMerge" };

    /// Continues a cherry-pick or revert that stopped on conflicts.
    static constexpr QLatin1String ContinueOperation { "gusu/Vcs/continueOperation" };

    /// Aborts a cherry-pick or revert that stopped on conflicts.
    static constexpr QLatin1String AbortOperation { "gusu/Vcs/abortOperation" };

    /// Opens the stash manager (create, pop, apply, drop).
    static constexpr QLatin1String ManageStashes { "gusu/Vcs/manageStashes" };
    static constexpr QLatin1String ManageTags { "gusu/Vcs/manageTags" };

    /// Pops the newest stash entry.
    static constexpr QLatin1String StashPop { "gusu/Vcs/stashPop" };
};

QT_END_NAMESPACE
