// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <QList>
#include <QMetaType>
#include <QDateTime>
#include <QString>
#include <QStringList>
#include <QtGlobal>

QT_BEGIN_NAMESPACE

/**
 * @enum SuVcsChangeKind
 * @brief How one side of a file changed in the working tree or in the staging area.
 *
 * @details The vocabulary is backend-neutral: @c staged is the provider's index/staging area,
 * @c unstaged is the working tree. A backend without a staging area leaves @c staged at
 * @c Untouched. @c Untracked is only meaningful on the unstaged side. @c Unmerged is used for a
 * conflicted path and is always paired with SuVcsFileStatus::conflict.
 */
enum class SuVcsChangeKind : int
{
    Untouched,
    Untracked,
    Added,
    Modified,
    Deleted,
    Renamed,
    Copied,
    TypeChanged,
    Unmerged
};

/**
 * @enum SuVcsSummaryStatus
 * @brief The one-glance state a project-tree row or an editor tab badge shows.
 *
 * @details The values keep the historic `SuVcsStatus` order (`Untouched = 0`, `New = 1`, ...)
 * so the project layer can alias this enum without changing saved roles or switch tables.
 * `Conflicted` is new. The detailed staged/unstaged kinds remain available on the record; the
 * summary only decides the single color/letter a compact surface can show.
 */
enum class SuVcsSummaryStatus : int
{
    Untouched,
    New,
    Modified,
    Renamed,
    Deleted,
    Conflicted
};

/**
 * @enum SuVcsOperation
 * @brief A multi-step operation in progress in a repository, if the backend can tell.
 *
 * @details The IDE displays this fact; it does not resolve the operation.
 */
enum class SuVcsOperation
{
    None,
    Merge,
    Rebase,
    CherryPick,
    Revert,
    Bisect
};

/**
 * @enum SuVcsRevision
 * @brief One stored version of a file, as read by the content API.
 *
 * @details The vocabulary is backend-neutral: @c Index is the staging area, @c WorkTree the
 * file on disk. A backend without a staging area may alias @c Index to @c Head. Consumers use
 * the values to label a diff (HEAD vs Index for a staged file, Index vs Working Tree for an
 * unstaged one) and to decide which operations apply.
 *
 * @c Base, @c Ours and @c Theirs select the three index stages of a conflicted path (base,
 * our side, their side). They are only meaningful while the path is unmerged; a stage that
 * does not exist (a modify/delete conflict has no "theirs" blob, for example) comes back as a
 * normal missing side with empty text.
 *
 * @c Commit names an arbitrary commit object: the request's @c revisionId carries its object
 * id. The commit list of one file, for instance, compares the selected commit against its first
 * parent. @c Empty is a pseudo revision for a side that has no object at all (the parent side of
 * a root commit); it is answered locally with an empty, non-error content and never runs the
 * backend.
 */
enum class SuVcsRevision : int
{
    Head,
    Index,
    WorkTree,
    Base,
    Ours,
    Theirs,
    Commit,
    Empty
};

/**
 * @struct SuVcsContentLimits
 * @brief The caps the content API applies to one file side.
 *
 * @details These mirror SuDiffModel::MaxBytesPerSide/MaxLinesPerSide so a side the provider
 * refuses is exactly a side the diff model would refuse; the editor layer stays free of VCS
 * vocabulary and the provider does not include an editor header. A side above either cap comes
 * back with @c tooLarge set and empty text.
 */
struct SuVcsContentLimits
{
    static constexpr qint64 MaxBytes = 8 * 1024 * 1024;
    static constexpr int MaxLines = 200000;
};

/**
 * @struct SuVcsContentRequest
 * @brief Reads one version of one file.
 *
 * @details @c root and @c path are absolute and @c path must be inside @c root; the provider
 * converts it to the repository-relative form its backend needs. Results are delivered
 * asynchronously so a command never blocks the GUI thread.
 */
struct SuVcsContentRequest
{
    QString root;
    QString path;
    SuVcsRevision revision { SuVcsRevision::Head };

    /// The commit object id when @c revision is SuVcsRevision::Commit; ignored otherwise.
    QString revisionId;
};

/**
 * @struct SuVcsFileContent
 * @brief One side of a file comparison.
 *
 * @details @c id is the service-assigned request id, so a consumer that changed its target can
 * ignore a late answer. A path that does not exist in the requested revision is a normal state
 * (@c exists false, empty text, empty error), not an error: a new file has no HEAD side and a
 * deleted file has no working-tree side. @c binary and @c tooLarge also carry empty text.
 * @c text is decoded UTF-8 with CRLF normalized to LF.
 */
struct SuVcsFileContent
{
    quint64 id { 0 };
    QString root;
    QString path;
    SuVcsRevision revision { SuVcsRevision::Head };
    QString revisionId;

    bool exists { false };
    bool binary { false };
    bool tooLarge { false };

    QString error;
    QString text;
};

/**
 * @enum SuVcsOperationKind
 * @brief The whole-file operation a request asked for.
 */
enum class SuVcsOperationKind : int
{
    Stage,
    Unstage,
    /// Restores the staged and working-tree versions from HEAD (a discard).
    Revert
};

/**
 * @struct SuVcsOperationResult
 * @brief The outcome of one stage/unstage request.
 *
 * @details @c paths echoes the absolute paths of the request. @c error is display text; the
 * caller re-reads status through the normal refresh path after a successful operation.
 */
struct SuVcsOperationResult
{
    quint64 id { 0 };
    SuVcsOperationKind kind { SuVcsOperationKind::Stage };
    QString root;
    QStringList paths;
    bool success { false };
    bool canceled { false };
    QString error;
};

/**
 * @struct SuVcsFileStatus
 * @brief One changed path, as reported by the provider's status command.
 *
 * @details @c path is repository-relative and always uses `/`. A trailing `/` is not stored;
 * @c directory marks an untracked directory entry. @c originalPath is set for a rename or a
 * copy and is empty otherwise.
 */
struct SuVcsFileStatus
{
    QString path;
    QString originalPath;

    SuVcsChangeKind staged { SuVcsChangeKind::Untouched };
    SuVcsChangeKind unstaged { SuVcsChangeKind::Untouched };

    bool conflict { false };
    bool submodule { false };
    bool directory { false };

    bool hasStagedChange() const
    {
        return staged != SuVcsChangeKind::Untouched;
    }

    bool hasUnstagedChange() const
    {
        return unstaged != SuVcsChangeKind::Untouched;
    }

    /**
     * @brief The compact state, with a deterministic precedence.
     *
     * @details Conflict wins; then a deletion on either side; then a staged rename/copy; then a
     * staged add or an untracked entry; then modified/type-changed; otherwise untouched. This
     * makes `AM` display as New, `RM` as Renamed, `MD` as Deleted and `MM` as Modified, while
     * the detailed kinds still drive tooltips and the Changes view.
     */
    SuVcsSummaryStatus summary() const
    {
        if (conflict || staged == SuVcsChangeKind::Unmerged || unstaged == SuVcsChangeKind::Unmerged)
        {
            return SuVcsSummaryStatus::Conflicted;
        }

        if (staged == SuVcsChangeKind::Deleted || unstaged == SuVcsChangeKind::Deleted)
        {
            return SuVcsSummaryStatus::Deleted;
        }

        if (staged == SuVcsChangeKind::Renamed || staged == SuVcsChangeKind::Copied ||
            unstaged == SuVcsChangeKind::Renamed || unstaged == SuVcsChangeKind::Copied)
        {
            return SuVcsSummaryStatus::Renamed;
        }

        if (staged == SuVcsChangeKind::Added || staged == SuVcsChangeKind::Untracked ||
            unstaged == SuVcsChangeKind::Untracked)
        {
            return SuVcsSummaryStatus::New;
        }

        if (staged == SuVcsChangeKind::Modified || unstaged == SuVcsChangeKind::Modified ||
            staged == SuVcsChangeKind::TypeChanged || unstaged == SuVcsChangeKind::TypeChanged)
        {
            return SuVcsSummaryStatus::Modified;
        }

        return SuVcsSummaryStatus::Untouched;
    }
};

/**
 * @struct SuVcsRepository
 * @brief A repository discovered for the workspace.
 *
 * @details @c root and @c metadataDir are absolute and cleaned. @c projects holds the names of
 * the opened projects whose roots map to this repository; two projects can share one repository.
 */
struct SuVcsRepository
{
    QString root;
    QString metadataDir;
    QString name;
    QStringList projects;
};

/**
 * @struct SuVcsRepositoryStatus
 * @brief A complete status snapshot for one repository.
 *
 * @details A snapshot replaces the previous one for the same root. @c error is non-empty when
 * the last refresh failed; @c files then still holds the last good result so the UI can show
 * stale data with a warning instead of flickering empty. @c revision increases only when the
 * snapshot actually changes. @c truncated is set when the provider hit a record or output cap.
 */
struct SuVcsRepositoryStatus
{
    QString root;
    QString metadataDir;
    QString name;

    QString branch;
    QString head;
    QString upstream;
    bool detached { false };
    bool unborn { false };
    int ahead { 0 };
    int behind { 0 };
    SuVcsOperation operation { SuVcsOperation::None };

    QList<SuVcsFileStatus> files;
    QString error;
    bool truncated { false };
    quint64 revision { 0 };
};

/**
 * @struct SuVcsCommitRequest
 * @brief Commits the staged changes of one repository with a message.
 *
 * @details @c root is the absolute repository root. @c message is the commit message as the
 * user typed it; the provider trims it for the emptiness check and passes it to the backend
 * unchanged otherwise (a multi-line message keeps its blank line between subject and body).
 * Only the index is committed: the caller stages what it wants first.
 */
struct SuVcsCommitRequest
{
    QString root;
    QString message;
    /// Replaces the current HEAD commit instead of creating a new one (`git commit --amend`).
    bool amend { false };
};

/**
 * @struct SuVcsCommitResult
 * @brief The outcome of one commit request.
 *
 * @details @c error is display text. A successful commit leaves the repository status refresh
 * to the normal coalesced path, so the Changes panel and the tab decorations update themselves.
 */
struct SuVcsCommitResult
{
    quint64 id { 0 };
    QString root;
    QString message;
    bool amend { false };
    bool success { false };
    bool canceled { false };
    QString error;
};

/**
 * @enum SuVcsConflictResolution
 * @brief How a whole-file conflict is settled.
 *
 * @details @c Ours and @c Theirs take index stage 2 or 3, write it to the working tree and stage
 * the result; a side that does not exist (modify/delete) is settled by removing the file.
 * @c MarkResolved keeps the working-tree content (the user removed the conflict markers) and
 * stages it. Only paths that currently have an unmerged index entry are accepted.
 */
enum class SuVcsConflictResolution : int
{
    Ours,
    Theirs,
    MarkResolved
};

/**
 * @struct SuVcsResolutionResult
 * @brief The outcome of one conflict-resolution request.
 *
 * @details @c paths echoes the absolute conflicted paths. A successful resolution stages the
 * result, so the normal status refresh moves the path out of the Merge Conflicts group.
 */
struct SuVcsResolutionResult
{
    quint64 id { 0 };
    QString root;
    QStringList paths;
    SuVcsConflictResolution resolution { SuVcsConflictResolution::MarkResolved };
    bool success { false };
    bool canceled { false };
    QString error;
};

/**
 * @enum SuVcsHunkOperation
 * @brief The direction of a hunk patch.
 */
enum class SuVcsHunkOperation : int
{
    /// Apply the patch to the index (stage the hunk).
    Stage,
    /// Reverse-apply the patch to the index (unstage the hunk).
    Unstage
};

/**
 * @struct SuVcsHunkRequest
 * @brief One hunk of a unified diff to apply to the index.
 *
 * @details @c patch is a complete unified diff for one hunk (agent-style `---`/`+++` headers
 * with repository-relative paths, then one `@@` section). The provider applies it with
 * `git apply --cached` (and `--reverse` for Unstage); it does not parse the patch further.
 */
struct SuVcsHunkRequest
{
    QString root;
    QString path;
    QByteArray patch;
    SuVcsHunkOperation operation { SuVcsHunkOperation::Stage };
};

/**
 * @struct SuVcsHunkResult
 * @brief The outcome of requestApplyHunk().
 */
struct SuVcsHunkResult
{
    quint64 id { 0 };
    QString root;
    QString path;
    SuVcsHunkOperation operation { SuVcsHunkOperation::Stage };
    bool success { false };
    bool canceled { false };
    QString error;
};

/**
 * @struct SuVcsLogRequest
 * @brief One history request, for a file or for the whole repository.
 *
 * @details @c maxEntries caps the returned commits; the provider asks for one extra to report
 * @c hasMore and follows renames. @c offset skips that many commits so the view can page past
 * the first answer. An empty @c path asks for the repository-wide history of HEAD instead of
 * one file's history (no rename following, no path filter).
 */
struct SuVcsLogRequest
{
    QString root;
    QString path;
    int maxEntries { 200 };
    int offset { 0 };
};

/// One file annotate (blame) request.
struct SuVcsBlameRequest
{
    QString root;
    QString path;
};

/// One blamed source line.
struct SuVcsBlameLine
{
    int line { 0 };
    QString commitId;
    QString shortId;
    QString author;
    QString authorEmail;
    QDateTime authorDate;
    QString summary;
};

/// The answer to requestBlame(): one entry per source line, in file order.
struct SuVcsBlameResult
{
    quint64 id { 0 };
    QString root;
    QString path;
    QList<SuVcsBlameLine> lines;
    bool success { false };
    bool canceled { false };
    QString error;
};

/**
 * @struct SuVcsCommitEntry
 * @brief One commit in a file's history.
 *
 * @details Both identities are carried because the history view shows the author and the
 * committer side by side (they differ after a rebase, a cherry-pick or an amend). @c parents
 * are the object ids of the parent commits, first parent first; a root commit has none.
 * @c refs holds display-ready branch/tag names pointing at the commit (no @c "HEAD -> " arrow,
 * no @c "tag: " prefix). @c subject is the first line, @c body the rest of the message.
 */
struct SuVcsCommitEntry
{
    QString id;
    QString shortId;
    QString author;
    QString authorEmail;
    QDateTime authorDate;
    QString committer;
    QString committerEmail;
    QDateTime committerDate;
    QStringList parents;
    QStringList refs;
    QString subject;
    QString body;
};

/**
 * @struct SuVcsCommitFile
 * @brief One path a commit touched, as listed by the history view's file pane.
 *
 * @details @c path is repository-relative and is the path in the commit; @c originalPath is the
 * pre-commit path of a rename or copy and is empty otherwise. @c kind is one of Added,
 * Modified, Deleted, Renamed, Copied or TypeChanged.
 */
struct SuVcsCommitFile
{
    QString path;
    QString originalPath;
    SuVcsChangeKind kind { SuVcsChangeKind::Modified };
};

/**
 * @struct SuVcsCommitFilesRequest
 * @brief Asks for the paths one commit touched.
 *
 * @details @c baseId is the commit the change set is taken against, normally the first parent;
 * an empty @c baseId asks for the root commit's change set (every path is an addition). The
 * caller reads the first parent from SuVcsCommitEntry::parents, so the provider never guesses
 * which side of a merge the user is looking at.
 */
struct SuVcsCommitFilesRequest
{
    QString root;
    QString commitId;
    QString baseId;
};

/**
 * @struct SuVcsCommitFilesResult
 * @brief The answer to requestCommitFiles().
 *
 * @details @c files follows the backend's path order. @c baseId echoes the request (empty for a
 * root commit) so the view can build the comparison without keeping the request around.
 */
struct SuVcsCommitFilesResult
{
    quint64 id { 0 };
    QString root;
    QString commitId;
    QString baseId;
    QList<SuVcsCommitFile> files;
    bool success { false };
    bool canceled { false };
    QString error;
};

/**
 * @struct SuVcsLogResult
 * @brief The answer to requestLog().
 *
 * @details @c offset echoes the request so an answer can be appended after the entries the view
 * already shows: a page with @c offset == 0 replaces the list, a larger offset extends it.
 */
struct SuVcsLogResult
{
    quint64 id { 0 };
    QString root;
    QString path;
    int offset { 0 };
    QList<SuVcsCommitEntry> entries;
    bool hasMore { false };
    bool success { false };
    bool canceled { false };
    QString error;
};

/**
 * @enum SuVcsRemoteOperation
 * @brief A network-facing operation against the repository's configured remote.
 *
 * @details @c Fetch updates the remote-tracking refs, @c Pull fetches and fast-forwards the
 * current branch, @c Push publishes the current branch's commits to its upstream. The provider
 * never prompts for credentials on the terminal: it runs Git with terminal prompts disabled,
 * so a repository that needs interactive authentication fails with Git's error instead of
 * blocking the UI.
 */
enum class SuVcsRemoteOperation : int
{
    Fetch,
    Pull,
    Push
};

/**
 * @enum SuVcsPullMode
 * @brief What a Pull does when the branch has moved on both sides.
 *
 * @details @c FastForwardOnly refuses to create a merge commit (`git pull --ff-only`),
 * @c Merge creates one (`--no-rebase`), and @c Rebase replays the local commits on top of the
 * upstream (`--rebase`). The value is a project setting: the project that owns the repository
 * decides, and the workspace-level @c gusu/vcs/pullMode is the fallback, so a repository that
 * needs merge pulls does not change how every other repository in the workspace pulls.
 */
enum class SuVcsPullMode : int
{
    FastForwardOnly,
    Merge,
    Rebase
};

/**
 * @struct SuVcsPullModeState
 * @brief The pull strategy in effect for one repository, and where it comes from.
 *
 * @details @c hasRepository is false when the queried path is not inside a known repository,
 * which is the only case a caller should treat as "nothing to show". @c projectOverride says the
 * owning project carries its own @c vcs/pullMode value; @c projectName names that project and is
 * empty while the workspace value is in effect.
 */
struct SuVcsPullModeState
{
    SuVcsPullMode mode { SuVcsPullMode::FastForwardOnly };
    bool hasRepository { false };
    bool projectOverride { false };
    QString projectName;
};

/**
 * @brief The Project settings key that stores one project's pull strategy.
 * @details Written to @c GusuProject.ini without the @c gusu/ prefix, like every project override.
 */
inline QLatin1String suVcsProjectPullModeKey()
{
    return QLatin1String { "vcs/pullMode" };
}

/// The workspace-level QcwSettings key a project without its own override falls back to.
inline QLatin1String suVcsWorkspacePullModeKey()
{
    return QLatin1String { "gusu/vcs/pullMode" };
}

/// @brief The stored spelling of @p mode; the same strings the workspace key has always used.
inline QString suVcsPullModeValue(SuVcsPullMode mode)
{
    switch (mode)
    {
    case SuVcsPullMode::Merge:
        return QStringLiteral("merge");
    case SuVcsPullMode::Rebase:
        return QStringLiteral("rebase");
    case SuVcsPullMode::FastForwardOnly:
        break;
    }
    return QStringLiteral("ff-only");
}

/// @brief @p value as a mode, or @p fallback for a missing, unknown or empty string.
inline SuVcsPullMode suVcsPullModeFromValue(const QString& value, SuVcsPullMode fallback = SuVcsPullMode::FastForwardOnly)
{
    if (value == QStringLiteral("merge"))
    {
        return SuVcsPullMode::Merge;
    }
    if (value == QStringLiteral("rebase"))
    {
        return SuVcsPullMode::Rebase;
    }
    if (value == QStringLiteral("ff-only"))
    {
        return SuVcsPullMode::FastForwardOnly;
    }
    return fallback;
}

/**
 * @struct SuVcsRemoteRequest
 * @brief One fetch/pull/push request for a repository.
 */
struct SuVcsRemoteRequest
{
    QString root;
    SuVcsRemoteOperation operation { SuVcsRemoteOperation::Fetch };
};

/**
 * @enum SuVcsCommitAction
 * @brief A non-interactive action that applies one existing commit to the current branch.
 *
 * @details Cherry-pick replays the commit on HEAD; Revert creates a new commit that undoes it.
 * Both can stop on conflicts with SuVcsOperation::CherryPick/Revert, which the generic
 * multi-step request can continue or abort. Multi-commit ranges and interactive sessions are
 * out of scope.
 */
enum class SuVcsCommitAction : int
{
    CherryPick,
    Revert
};

/// One single-commit cherry-pick or revert request.
struct SuVcsPickRequest
{
    QString root;
    QString commitId;
    SuVcsCommitAction action { SuVcsCommitAction::CherryPick };
};

/// The outcome of requestPick().
struct SuVcsPickResult
{
    quint64 id { 0 };
    QString root;
    QString commitId;
    SuVcsCommitAction action { SuVcsCommitAction::CherryPick };
    bool success { false };
    bool canceled { false };
    /// Git stopped with conflicts and is now in the matching operation state.
    bool conflicts { false };
    QString error;
    QString output;
};

/// One lightweight tag request at @p commitId (empty means HEAD).
struct SuVcsTagRequest
{
    QString root;
    QString name;
    QString commitId;
};

/// The outcome of requestCreateTag().
struct SuVcsTagResult
{
    quint64 id { 0 };
    QString root;
    QString name;
    QString commitId;
    bool success { false };
    bool canceled { false };
    QString error;
};

/// One tag ref (`refs/tags/<name>`); objectType is `commit` or `tag` (annotated).
struct SuVcsTagEntry
{
    QString name;
    QString commitId;
    QString objectType;
};

struct SuVcsTagListRequest
{
    QString root;
};

struct SuVcsTagListResult
{
    quint64 id { 0 };
    QString root;
    QList<SuVcsTagEntry> tags;
    bool success { false };
    bool canceled { false };
    QString error;
};

struct SuVcsTagDeleteRequest
{
    QString root;
    QString name;
};

struct SuVcsTagDeleteResult
{
    quint64 id { 0 };
    QString root;
    QString name;
    bool success { false };
    bool canceled { false };
    QString error;
};

/// Pushes one tag to the `origin` remote (the tag name is never an option).
struct SuVcsTagPushRequest
{
    QString root;
    QString name;
};

struct SuVcsTagPushResult
{
    quint64 id { 0 };
    QString root;
    QString name;
    bool success { false };
    bool canceled { false };
    QString error;
    QString output;
};

/// Fetches all tags from the configured remotes (`git fetch --tags --prune`).
struct SuVcsTagFetchRequest
{
    QString root;
};

struct SuVcsTagFetchResult
{
    quint64 id { 0 };
    QString root;
    bool success { false };
    bool canceled { false };
    QString error;
    QString output;
};

/**
 * @struct SuVcsRemoteResult
 * @brief The outcome of requestRemote().
 *
 * @details @c output is Git's own (trimmed) stdout+stderr, which is the only progress summary
 * the UI can show without parsing porcelain output; it is empty on a silent success.
 */
struct SuVcsRemoteResult
{
    quint64 id { 0 };
    QString root;
    SuVcsRemoteOperation operation { SuVcsRemoteOperation::Fetch };
    bool success { false };
    bool canceled { false };
    QString error;
    QString output;
};

/**
 * @struct SuVcsBranch
 * @brief One branch a merge or rebase can name.
 *
 * @details @c name is the short name (the exact token passed back to Git), @c fullRef the
 * symbolic ref, @c id a short object id. @c current marks the checked-out local branch, which
 * cannot be its own merge/rebase target. @c remote marks a remote-tracking branch
 * (`origin/main`); both kinds are valid merge/rebase revisions.
 */
struct SuVcsBranch
{
    QString name;
    QString fullRef;
    QString id;
    QString upstream;
    bool current { false };
    bool remote { false };
};

/// One branch list request; @c root is the repository root.
struct SuVcsBranchListRequest
{
    QString root;
};

/// The answer to requestBranches().
struct SuVcsBranchListResult
{
    quint64 id { 0 };
    QString root;
    QList<SuVcsBranch> branches;
    bool success { false };
    bool canceled { false };
    QString error;
};

/**
 * @struct SuVcsBranchSwitchRequest
 * @brief Switches the working tree to a local branch, optionally creating it.
 *
 * @details @c create starts the branch at the current HEAD (`git checkout -b`); otherwise the
 * named local branch is checked out. The caller is responsible for saving or refusing dirty
 * editors first and for resolving the target repository. Switching is refused while a
 * merge/rebase/cherry-pick/revert is in progress, because those operations are bound to the
 * current branch.
 */
struct SuVcsBranchSwitchRequest
{
    QString root;
    QString branch;
    bool create { false };
};

/// The outcome of requestBranchSwitch().
struct SuVcsBranchSwitchResult
{
    quint64 id { 0 };
    QString root;
    QString branch;
    bool create { false };
    bool success { false };
    bool canceled { false };
    QString error;
};

/**
 * @enum SuVcsIntegrationKind
 * @brief How another revision is brought into the current branch.
 *
 * @details @c Merge creates a merge commit (or fast-forwards); @c Rebase replays the current
 * branch's commits onto the chosen revision. A conflict stops the integration with the
 * repository in the matching SuVcsOperation state; the caller resolves the paths and then
 * commits (merge) or continues/skips/aborts the rebase.
 */
enum class SuVcsIntegrationKind : int
{
    Merge,
    Rebase
};

/// One "merge this revision" / "rebase onto this revision" request.
struct SuVcsIntegrationRequest
{
    QString root;
    QString revision;
    SuVcsIntegrationKind kind { SuVcsIntegrationKind::Merge };
};

/**
 * @struct SuVcsIntegrationResult
 * @brief The outcome of requestIntegration().
 *
 * @details A conflict is not a failure: Git left the repository mid-operation, so
 * @c success is true and @c conflicts tells the UI to explain the next step. @c output carries
 * Git's summary ("Already up to date.", the merge commit line, ...).
 */
struct SuVcsIntegrationResult
{
    quint64 id { 0 };
    QString root;
    QString revision;
    SuVcsIntegrationKind kind { SuVcsIntegrationKind::Merge };
    bool success { false };
    bool canceled { false };
    bool conflicts { false };
    QString error;
    QString output;
};

/**
 * @enum SuVcsMultiStepAction
 * @brief What to do with a repository that stopped mid-operation.
 */
enum class SuVcsMultiStepAction : int
{
    Continue,
    Skip,
    Abort
};

/// One continue/skip/abort request for the operation currently in progress.
struct SuVcsMultiStepRequest
{
    QString root;
    SuVcsOperation operation { SuVcsOperation::Rebase };
    SuVcsMultiStepAction action { SuVcsMultiStepAction::Continue };
};

/// The outcome of requestMultiStep().
struct SuVcsMultiStepResult
{
    quint64 id { 0 };
    QString root;
    SuVcsOperation operation { SuVcsOperation::Rebase };
    SuVcsMultiStepAction action { SuVcsMultiStepAction::Continue };
    bool success { false };
    bool canceled { false };
    /// The operation is still in progress because the continued step conflicted again.
    bool conflicts { false };
    QString error;
    QString output;
};

/**
 * @enum SuVcsStashAction
 * @brief The stash operation a request asks for.
 *
 * @details @c Push saves the working-tree (and, when requested, untracked) changes and
 * restores the clean tree; @c Pop applies the entry and drops it; @c Apply keeps the entry;
 * @c Drop removes it. @c index is the `stash@{N}` position from SuVcsStashEntry.
 */
enum class SuVcsStashAction : int
{
    Push,
    Pop,
    Apply,
    Drop
};

/// One stash request.
struct SuVcsStashRequest
{
    QString root;
    SuVcsStashAction action { SuVcsStashAction::Push };
    int index { 0 };
    QString message;
    bool includeUntracked { true };
    /// Absolute paths to include in a Push; empty means every change. Ignored by pop/apply/drop.
    QStringList paths;
};

/// The outcome of requestStash().
struct SuVcsStashResult
{
    quint64 id { 0 };
    QString root;
    SuVcsStashAction action { SuVcsStashAction::Push };
    int index { 0 };
    bool success { false };
    bool canceled { false };
    QString error;
    QString output;
};

/// One stash entry, newest first (`stash@{0}` is the top of the stack).
struct SuVcsStashEntry
{
    int index { 0 };
    QString id;
    QString message;
    QDateTime date;
};

/// Requests the changed files of one stash entry.
struct SuVcsStashFilesRequest
{
    QString root;
    int index { 0 };
};

/// The answer to requestStashFiles(); first-parent diff of the stash commit.
struct SuVcsStashFilesResult
{
    quint64 id { 0 };
    QString root;
    int index { 0 };
    QList<SuVcsCommitFile> files;
    bool success { false };
    bool canceled { false };
    QString error;
};

/// One stash list request.
struct SuVcsStashListRequest
{
    QString root;
};

/// The answer to requestStashList().
struct SuVcsStashListResult
{
    quint64 id { 0 };
    QString root;
    QList<SuVcsStashEntry> entries;
    bool success { false };
    bool canceled { false };
    QString error;
};

Q_DECLARE_METATYPE(SuVcsFileStatus)
Q_DECLARE_METATYPE(SuVcsRepository)
Q_DECLARE_METATYPE(SuVcsRepositoryStatus)
Q_DECLARE_METATYPE(SuVcsFileContent)
Q_DECLARE_METATYPE(SuVcsOperationResult)
Q_DECLARE_METATYPE(SuVcsCommitResult)
Q_DECLARE_METATYPE(SuVcsResolutionResult)
Q_DECLARE_METATYPE(SuVcsHunkResult)
Q_DECLARE_METATYPE(SuVcsLogResult)
Q_DECLARE_METATYPE(SuVcsCommitFilesResult)
Q_DECLARE_METATYPE(SuVcsBlameResult)
Q_DECLARE_METATYPE(SuVcsPickResult)
Q_DECLARE_METATYPE(SuVcsTagResult)
Q_DECLARE_METATYPE(SuVcsTagListResult)
Q_DECLARE_METATYPE(SuVcsTagDeleteResult)
Q_DECLARE_METATYPE(SuVcsTagPushResult)
Q_DECLARE_METATYPE(SuVcsTagFetchResult)
Q_DECLARE_METATYPE(SuVcsRemoteResult)
Q_DECLARE_METATYPE(SuVcsBranchListResult)
Q_DECLARE_METATYPE(SuVcsBranchSwitchResult)
Q_DECLARE_METATYPE(SuVcsIntegrationResult)
Q_DECLARE_METATYPE(SuVcsMultiStepResult)
Q_DECLARE_METATYPE(SuVcsStashResult)
Q_DECLARE_METATYPE(SuVcsStashListResult)
Q_DECLARE_METATYPE(SuVcsStashFilesResult)

QT_END_NAMESPACE
