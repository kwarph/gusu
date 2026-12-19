// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuTreeView.h"

#include <QHash>
#include <QList>

QT_BEGIN_NAMESPACE

class QAction;
class QToolBar;
class QcwCommandHandler;
class SuPathChangeSink;
class SuProjectBuildFileSync;
class SuProjectIncludeSync;
class QMenu;
class SuProjectViewPrivate;

class GUSU_EXPORT SuProjectView : public SuTreeView
{
    Q_OBJECT

public:                                                                 // The part of contracts
    static constexpr QLatin1String NewMenu { "SuProjectView/newMenu" }; // SuWindow's "File > New" menu
    static constexpr QLatin1String Refresh { "SuProjectView/refresh" };
    static constexpr QLatin1String OpenProjects { "SuProjectView/openProjects" };
    static constexpr QLatin1String CloseProjects { "SuProjectView/closeProjects" };
    static constexpr QLatin1String ProjectProperties { "SuProjectView/projectProperties" };
    static constexpr QLatin1String ProjectPreferences { "SuProjectView/projectPreferences" };
    static constexpr QLatin1String RemoveProject { "SuProjectView/removeProject" };
    static constexpr QLatin1String Rename { "SuProjectView/rename" };
    static constexpr QLatin1String Cut { "SuProjectView/cut" };
    static constexpr QLatin1String Copy { "SuProjectView/copy" };
    static constexpr QLatin1String Paste { "SuProjectView/paste" };
    static constexpr QLatin1String Delete { "SuProjectView/delete" }; // projects/directories/files
    static constexpr QLatin1String LinkWithEditor { "SuProjectView/linkWithEditor" };
    static constexpr QLatin1String OpenInFileManager { "SuProjectView/openInFileManager" };

public:
    /**
     * @brief Builds a view that is not usable until the creator calls setupUi().
     * @details The view never creates or attaches a model itself. The creator passes the
     * process-wide SuProjectModel and a SuProjectProxyModel of its own through
     * SuTreeView::setupUi(); every view therefore shows the same rows while sorting and
     * filtering stay per view.
     */
    explicit SuProjectView(QWidget* parent = nullptr);
    ~SuProjectView() override;

    QHash<QString, QcwCommandHandler*> commandHandlers() const override;

    /// The absolute path of the current row, or an empty string without a selection.
    QString currentPath() const;

    /// True when the current row is a file.
    bool currentIsFile() const;

    /**
     * @brief The directory a new file belongs in for the current row.
     * @details The selected folder, the parent of the selected file, or the project root when the
     *          project node is current. `File > New` uses it so a right click on a subfolder in the
     *          tree creates the file in that subfolder instead of at the project root.
     * @return An absolute path; empty when nothing is selected.
     */
    QString targetDirectory() const;

    /// Adds this view's own hard-filter configuration to the saved view state.
    void saveExtraState(QVariantMap& state) const override;

    /// Restores the hard-filter configuration saved with this view.
    void restoreExtraState(const QVariantMap& state) override;

    /// The view's top-right toolbar: Expand All, Collapse All and Project Filters.
    QToolBar* topRightToolBar() const override;

    /// The project owning the selected row, or empty when nothing is selected.
    QString currentProjectName() const;

    /// Absolute file/directory paths of every selected row, deduplicated. Virtual nodes are
    /// skipped; a closed project node still contributes its directory. Find in Files uses this
    /// for its "Selected resources" scope.
    QStringList selectedPaths() const;

    /**
     * @brief Installs the owner of the paths this view changes on disk.
     *
     * @details The view performs rename/delete/move from the tree and reports them through
     * this sink (see SuPathChangeSink) instead of knowing about editors. The creator passes
     * the editor service; a view without a sink still works and changes the disk only.
     */
    void setPathChangeSink(SuPathChangeSink* sink);

    /**
     * @brief Installs the build-file synchronizer this view drives.
     *
     * @details It receives the automatic create/move/remove notifications through
     * SuProjectFileOperations, and it backs the context-menu `Add Existing Files...` action (the
     * view owns the file picker and the summary dialog; the service never shows UI). A view
     * without one hides that action and still performs every filesystem operation.
     */
    void setResourceSync(SuProjectBuildFileSync* sync);

    /**
     * @brief Installs the include synchronizer that follows header renames/moves.
     * @details Optional and language-specific; the C/C++ view passes the C++ plugin's service.
     * A view without one still renames files on disk.
     */
    void setIncludeSync(SuProjectIncludeSync* sync);

signals:
    /// A file was activated; the IDE profile supplies the editor service that opens it.
    void fileActivated(const QString& path);

    /// A file was explicitly opened with @p editorType from Open With.
    void fileActivatedWith(const QString& path, const QString& editorType);

    /// The context menu is about to show; @p path is the current row's absolute path.
    void contextMenuAboutToShow(QMenu* menu, const QString& path, bool isFile);

protected:
    void retranslateUi() override;
    void prepareExtraActions() override;
    void updateActionsState() override;
    bool postSetupUi() override;
    bool eventFilter(QObject* watched, QEvent* event) override;
    void excludeRows() override;

private:
    void populateToolBar();

    SuProjectViewPrivate* impl;
    friend class SuProjectViewPrivate;
};

QT_END_NAMESPACE
