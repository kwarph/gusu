// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"
#include "SuVcsTypes.h"

#include <QList>
#include <QString>
#include <QcwTreeModel.h>

QT_BEGIN_NAMESPACE

class SuVcsChangesModelPrivate;

/**
 * @enum SuVcsChangesArea
 * @brief The fixed group a changed file row belongs to.
 *
 * @details @c Conflict is the merge-conflict group, @c Staged the index/producer staging area
 * and @c Unstaged the working tree. The order is the display order and is part of the model's
 * contract: groups never move, whatever the service reports.
 */
enum class SuVcsChangesArea : int
{
    Conflict = 0,
    Staged,
    Unstaged
};

/**
 * @struct SuVcsChangesRoles
 * @brief The item roles SuVcsChangesModel answers.
 *
 * @details Every row carries RepositoryRootRole. A group row answers IsGroupRole and AreaRole;
 * a file row answers AreaRole, PathRole, OriginalPathRole, StatusRole and IsDirectoryRole.
 * Note rows (a repository error or a truncated status) answer none of the file roles.
 * ToolTipRole duplicates Qt::ToolTipRole so a consumer that only knows this header does not
 * have to import Qt's role enum.
 */
struct SuVcsChangesRoles
{
    enum Role
    {
        /// bool: true on the Merge Conflicts / Staged Changes / Changes group rows.
        IsGroupRole = Qt::UserRole + 1,

        /// QString: the absolute repository root of the row, on every row.
        RepositoryRootRole,

        /// int: a SuVcsChangesArea on a group or file row; -1 on a repository or note row.
        AreaRole,

        /// QString: the absolute path of a file row; empty on every other row.
        PathRole,

        /// QString: the absolute original path of a renamed/copied file row; empty otherwise.
        OriginalPathRole,

        /// int: the SuVcsChangeKind this file row displays. A conflict row reports Unmerged.
        StatusRole,

        /// bool: true when the row is an untracked directory entry rather than a file.
        IsDirectoryRole,

        /// QString: the complete tooltip text of the row.
        ToolTipRole
    };
};

/**
 * @class SuVcsChangesModel
 * @brief The repository/group/file rows of the Changes panel.
 *
 * @details This is presentation data, owned by the Changes view creator and shared by every
 * window. It knows the service's vocabulary and snapshots but never includes `SuVcsService.h`.
 *
 * Layout (one `Resource` column):
 *
 * ```text
 * gusu — main ↑2 ↓1
 *   Merge Conflicts (1)
 *     !  src/merge.cpp
 *   Staged Changes (2)
 *     A  src/new.cpp
 *     R  src/renamed.cpp
 *   Changes (3)
 *     M  src/main.cpp
 *     M  src/staged_and_modified.cpp
 *     U  build-untracked/
 * ```
 *
 * Only repositories with changes or an error are shown. A conflicted file appears only in
 * Merge Conflicts; a file with both staged and unstaged changes appears once in each of the
 * other two groups. Repositories are ordered by name then root, files by relative path
 * (case-insensitive), and the groups keep the fixed SuVcsChangesArea order.
 *
 * setStatus() updates in place: a snapshot is diffed against the rows already shown, so an
 * unchanged file row keeps its QcwTreeItem identity, only inserted/removed/changed file rows
 * produce row signals, and a group row survives a change of its file set. This is what lets a
 * view keep the user's expansion state across the frequent save-triggered refreshes. changed()
 * is emitted after every mutation for the view's status line.
 */
class GUSU_EXPORT SuVcsChangesModel : public QcwTreeModel
{
    Q_OBJECT
public:
    explicit SuVcsChangesModel(QObject* parent = nullptr);
    ~SuVcsChangesModel() override;

    /**
     * @brief Replaces the known repository set and updates repository names in place.
     * @details Rows whose root is no longer in @p repositories are removed; a known repository
     * without a row stays invisible until a status with changes or an error arrives. The
     * service emits repositoriesChanged() for a mapping-only change too, so this must not
     * rebuild the rows that survive.
     */
    void setRepositories(const QList<SuVcsRepository>& repositories);

    /**
     * @brief Applies one complete snapshot for its repository.
     * @details Inserts the repository row when it is new, updates labels in place, and diffs
     * each group's file rows. A snapshot without files, error and truncation removes the
     * repository row (a clean repository is not shown).
     */
    void setStatus(const SuVcsRepositoryStatus& status);

    /// Drops every row under @p root; the repository is no longer known to the service.
    void removeRepository(const QString& root);

    /// Empties the model and forgets the known repository set.
    void clear();

    /// The number of repository rows currently shown (repositories with changes or errors).
    int repositoryCount() const;

    /// The number of repositories the service last reported, shown or clean.
    int knownRepositoryCount() const;

    /// Unique non-conflict files with a staged or unstaged change.
    int changeCount() const;

    /// Unique conflicted files.
    int conflictCount() const;

    /// Repositories whose current snapshot carries an error.
    int errorCount() const;

    /// Repositories whose current snapshot was truncated.
    int truncatedCount() const;

    /// "Merge in progress", "Merge, Rebase in progress", ... for the repositories on screen;
    /// empty when none has an operation. The Changes view appends it to its status line so a
    /// conflicted merge/rebase is visible without opening the Vcs menu.
    QString operationSummary() const;

    /// True when @p index names one of the three fixed group rows.
    bool isGroup(const QModelIndex& index) const;

    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;

signals:
    /// Emitted after every public mutation, for the view's status line.
    void changed();

protected:
    QcwTreeItem* createItem() const override;
    const QStringList& columnLabels() const override;
    void clearExtraData() override;

private:
    SuVcsChangesModelPrivate* impl;

    friend class SuVcsChangesModelPrivate;
};

QT_END_NAMESPACE
