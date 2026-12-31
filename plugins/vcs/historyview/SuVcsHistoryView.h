// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuTableView.h"
#include "SuTextHighlight.h"
#include "SuVcsHistoryTarget.h"
#include "SuVcsTypes.h"

#include <QString>
#include <QVariantMap>

#include <functional>

QT_BEGIN_NAMESPACE

class QShowEvent;
class QToolBar;
class QcwTreeProxyModel;
class SuVcsCommitFilesModel;
class SuVcsHistoryViewPrivate;
class SuVcsService;

/**
 * @class SuVcsHistoryView
 * @brief The commit history of one file, with the selected commit's details, files and diff.
 *
 * @details The view follows the shape of the reference IDE's History view: a commit table (id with its
 * refs, subject, author, authored date, committer, committed date), the list of files that
 * commit touched and a diff of the selected file against the commit's first parent. There is
 * no separate details pane: the complete commit text is the id cell's tooltip and Copy Commit
 * Details puts it on the clipboard. It is one view per window (the perspective pre-creates
 * it): opening the history of another file retargets the same view.
 *
 * Everything is asynchronous. The view owns the log request and the commit-files request and
 * drops answers whose id does not match the current target; the diff is a nested
 * SuVcsDiffView, which already handles its own request pairing. It never runs Git and never
 * reads the repository itself: the commit table and the metadata come from the service's log
 * API, the file list from the commit-files API and the two snapshots from the content API
 * (SuVcsRevision::Commit, or SuVcsRevision::Empty for a side that has no object).
 *
 * The view is presentation-only: the creator owns the service calls for commit actions and
 * tags, the comparison tabs and the read-only snapshot editors. The view emits
 * compareRequested(), openVersionRequested(), commitActionRequested() and tagRequested().
 *
 * Unlike the old core view this class lives in the `gsvcshistoryview` plugin. Core code only
 * knows the SuVcsHistoryTarget interface it implements.
 */
class SuVcsHistoryView : public SuTableView, public SuVcsHistoryTarget
{
    Q_OBJECT
    Q_INTERFACES(SuVcsHistoryTarget)
public:
    /**
     * @struct CompareSide
     * @brief One side of a comparison requested from the History view.
     *
     * @details Mirrors SuVcsDiffView::Side without making this header depend on the diff view.
     * The creator that knows the diff view type opens the standalone comparison tab.
     */
    struct CompareSide
    {
        QString path;
        SuVcsRevision revision { SuVcsRevision::Head };
        QString revisionId;
    };

    explicit SuVcsHistoryView(QWidget* parent = nullptr);
    ~SuVcsHistoryView() override;

    /**
     * @brief Installs the model pair of the changed-files pane.
     *
     * @details The creator owns the model (one per view); it must be installed before setupUi()
     * because postSetupUi() builds the file pane. Without it setupUi() fails.
     */
    void setFilesModel(SuVcsCommitFilesModel* model, QcwTreeProxyModel* proxy);

    /// Borrows the service; a null argument makes the view resolve SuServices::get<SuVcsService>()
    /// when it next needs one.
    void setService(SuVcsService* service);

    void setTarget(const QString& repositoryRoot, const QString& absolutePath) override;
    QString repositoryRoot() const override;
    QString path() const override;

    /// Requests the log again, keeping the current commit/file selection when possible.
    void refresh() override;

    /// Selects @p commitId, refreshing the log first when it is not loaded yet.
    void revealCommit(const QString& commitId) override;

    /**
     * @brief Supplies syntax roles for the diff snapshots.
     *
     * @details The creator resolves the editor plugin that owns the path, exactly like the
     * standalone VCS diff view. A missing function leaves the panes uncoloured.
     */
    using HighlightFunction = std::function<SuTextHighlightSpans(const QString& path, const QString& text)>;
    void setHighlightFunction(HighlightFunction function);

    /**
     * @brief Asks the user where to write an exported version.
     *
     * @details The default opens QFileDialog::getSaveFileName(). A host with its own file
     * picker (or a test that must not open a modal dialog) can replace it; returning an empty
     * string cancels the export. This is the one deliberate injection seam the view exposes
     * outside the creator/interface contract.
     */
    using ExportPathChooser = std::function<QString(const QString& suggestedPath)>;
    void setExportPathChooser(ExportPathChooser chooser);

    QToolBar* topRightToolBar() const override;

    void saveExtraState(QVariantMap& state) const override;
    void restoreExtraState(const QVariantMap& state) override;

signals:
    /**
     * @brief A comparison of the selected history file was requested.
     *
     * @details Emitted for Compare With Previous Version (the selected commit's first parent,
     * or Empty for a root/added file) and Compare With Working Tree (the commit side against
     * SuVcsRevision::WorkTree). The creator connects it to SuVcsDiffOpener, so the view itself
     * does not know the diff view type or the window's tab folder.
     */
    void compareRequested(const QString& repositoryRoot,
                          const SuVcsHistoryView::CompareSide& left,
                          const SuVcsHistoryView::CompareSide& right);

    /// The user asked to apply one commit to the current branch (cherry-pick or revert).
    void commitActionRequested(const QString& repositoryRoot, const QString& commitId, SuVcsCommitAction action);

    /// The user asked to create a lightweight tag at the selected commit.
    void tagRequested(const QString& repositoryRoot, const QString& commitId);

    /**
     * @brief The selected file at the selected commit is ready to be opened read-only.
     *
     * @details Emitted after Open This Version read the commit's content. The creator forwards
     * it to SuEditorService::openSnapshot(); the view itself never asks the editor service to
     * show a pseudo path.
     */
    void openVersionRequested(const QString& sourcePath,
                              const QString& commitId,
                              const QString& revisionLabel,
                              const QString& text,
                              const QString& readOnlyReason);

protected:
    bool postSetupUi() override;
    void prepareExtraActions() override;
    void updateActionsState() override;
    void retranslateUi() override;
    void showEvent(QShowEvent* event) override;

private:
    /// Requests the next page after the commits already shown; no-op without hasMore.
    void loadMore();

    SuVcsHistoryViewPrivate* impl;

    friend class SuVcsHistoryViewPrivate;
};

QT_END_NAMESPACE

Q_DECLARE_METATYPE(SuVcsHistoryView::CompareSide)
