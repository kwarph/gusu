// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuTreeView.h"
#include "SuVcsChangesModel.h"
#include "SuVcsChangesTarget.h"

#include <QString>
#include <QStringList>

QT_BEGIN_NAMESPACE

class QToolBar;
class SuVcsChangesViewPrivate;

/**
 * @class SuVcsChangesView
 * @brief The shared Changes panel: repository / group / file rows over the VCS snapshots.
 *
 * @details The panel only presents. Its source model is owned by SuVcsChangesViewCreator (one
 * per process, shared by every window, like Problems); the creator also creates the per-view
 * filter proxy and passes both to setupUi(), so the view creates no model. Each view owns its
 * proxy and selection. The view knows no VCS service and no editor:
 *
 * - fileActivated() reports the absolute path of a double-clicked file row; the creator checks
 *   QFileInfo::isFile() and asks SuEditorService for the tab, so a deleted file or an untracked
 *   directory produces a notification instead of an empty editor;
 * - refreshRequested() is the top-right Refresh action; the creator forwards it to
 *   SuVcsService::requestRefreshAll();
 * - diffRequested(), stageRequested() and unstageRequested() are the toolbar and context-menu
 *   actions. The view reports rows and their group, the creator maps a row to HEAD/Index/
 *   WorkTree revisions and forwards the operations to the service. Double-click activation
 *   opens the file separately from the diff action;
 * - commitRequested() is the Commit... action. It is enabled only when one repository has
 *   staged rows (a selection picks the repository; without one, only a single staged repository
 *   qualifies), and the creator opens SuVcsCommitDialog for it;
 * - markResolvedRequested() is the Mark Resolved action for selected conflict rows; the creator
 *   stages the edited working-tree content through the service's conflict resolution request.
 *
 * The one-line status at the top of the panel counts changes, repositories, conflicts and
 * errors, and also carries the empty state ("No changes.", "No repositories.", or the
 * service's last error). Sorting stays off: header sorting would reorder the fixed groups and
 * override the model's path order.
 */
class SuVcsChangesView : public SuTreeView, public SuVcsChangesTarget
{
    Q_OBJECT
    Q_INTERFACES(SuVcsChangesTarget)
public:
    explicit SuVcsChangesView(QWidget* parent = nullptr);
    ~SuVcsChangesView() override;

    /// False when the model pair could not be installed; the creator then discards the view.
    bool isReady() const;

    /// The repository root of the current row/selection, or an empty string. Repository-level
    /// commands use it when this panel is the current view, so a multi-repository workspace has
    /// an unambiguous target without returning to the project tree.
    QString currentRepositoryRoot() const override;

    /// Replaces the service-level error and refreshes the status line.
    void setServiceError(const QString& error);

    /// The panel's top-right toolbar (Refresh in V1).
    QToolBar* topRightToolBar() const override;

signals:
    /// A file row was activated. The path is absolute; the creator decides whether it opens.
    void fileActivated(const QString& absolutePath);

    /// The user pressed Refresh. The creator asks the service for discovery + all statuses.
    void refreshRequested();

    /**
     * @brief The user asked to compare one file row.
     * @param repositoryRoot The absolute repository root of the row.
     * @param absolutePath The absolute path of the row's file.
     * @param originalPath The absolute original path of a rename row, empty otherwise.
     * @param area The group the row belongs to; a conflict row makes the creator compare the
     *             ours/theirs merge stages instead of HEAD/Index/WorkTree.
     *
     * @details Activation opens the file; the diff has its own entry: the toolbar action and
     * the context menu.
     */
    void diffRequested(const QString& repositoryRoot,
                       const QString& absolutePath,
                       const QString& originalPath,
                       SuVcsChangesArea area);

    /// Whole-file stage of the selected working-tree rows, grouped by repository.
    void stageRequested(const QString& repositoryRoot, const QStringList& absolutePaths);

    /// Whole-file unstage of the selected staged rows, grouped by repository.
    void unstageRequested(const QString& repositoryRoot, const QStringList& absolutePaths);

    /**
     * @brief The user asked to discard the selected files' changes.
     *
     * @details Rows that cannot be restored from HEAD (new/untracked files and conflicts) and
     * directories are left out before this signal; the creator confirms the destructive action.
     */
    void revertRequested(const QString& repositoryRoot, const QStringList& absolutePaths);

    /// The user asked to discard every tracked change of one repository (Revert All...).
    void revertAllRequested(const QString& repositoryRoot, const QStringList& absolutePaths);

    /// The user asked to keep the edited working-tree content of the selected conflicted files.
    void markResolvedRequested(const QString& repositoryRoot, const QStringList& absolutePaths);

    /**
     * @brief The user asked to stage every working-tree change of one repository.
     *
     * @details The view resolves the repository and sends all of its unstaged file rows as one
     * batch through the same path as a multi-row Stage; conflicted rows are never included.
     */
    void stageAllRequested(const QString& repositoryRoot, const QStringList& absolutePaths);

    /// The user asked to commit the staged changes of one repository.
    void commitRequested(const QString& repositoryRoot);

    /**
     * @brief The user asked to stash only the selected files of one repository.
     *
     * @details Directories and conflict rows are excluded; untracked selected files are
     * included. The creator asks for an optional message and calls requestStash() with the
     * absolute paths, so a partial stash never touches the other changes in the worktree.
     */
    void stashRequested(const QString& repositoryRoot, const QStringList& absolutePaths);

protected:
    bool postSetupUi() override;
    void prepareExtraActions() override;
    void updateActionsState() override;
    void retranslateUi() override;

private:
    SuVcsChangesViewPrivate* impl;

    friend class SuVcsChangesViewPrivate;
};

QT_END_NAMESPACE
