// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuTreeView.h"

QT_BEGIN_NAMESPACE

class QAction;
class QcwLambdaCommandHandler;
class QToolBar;
struct SuBuildArtifact;
struct SuDebugLaunchRequest;
class SuBuildGate;
class SuExecutablesProxyModel;

/**
 * @class SuExecutablesView
 * @brief Tree of build artifacts grouped by project and configuration.
 *
 * @details The view owns no artifacts: the creator-owned model holds the shared snapshot and
 * this view uses its own proxy for the Show Tests gate and the text filter. Double-click,
 * Enter and the Run action start the selected executable through SuRunService; Refresh asks
 * the build service to rescan.
 */
class GUSU_EXPORT SuExecutablesView : public SuTreeView
{
    Q_OBJECT
public:
    explicit SuExecutablesView(QWidget* parent = nullptr);

    QToolBar* topRightToolBar() const override;
    QHash<QString, QcwCommandHandler*> commandHandlers() const override;

    bool showTests() const;
    void setShowTests(bool show);

protected:
    void retranslateUi() override;
    void prepareExtraActions() override;
    void updateActionsState() override;
    bool postSetupUi() override;

private:
    void populateToolBar();
    void runSelected();
    void debugSelected();
    void configureRun();
    void configureDebug();
    void attachToProcess();
    void openContainingFolder();
    void copyPath();
    void refreshArtifacts();
    bool canRun() const;
    bool canDebug() const;
    bool hasSelectedArtifact() const;
    void showStatus(const QString& message);
    bool artifactAt(const QModelIndex& proxyIndex, SuBuildArtifact* artifact) const;
    QString artifactProjectDirectory(const SuBuildArtifact& artifact) const;
    void expandInitialRows();
    SuBuildGate* launchGate();

    /// Build the artifact's project, then start the run/debug action it was selected for.
    void runWhenBuilt(const SuBuildArtifact& artifact);
    void debugWhenBuilt(const SuBuildArtifact& artifact);
    void configureDebugWhenBuilt(const SuDebugLaunchRequest& request,
                                 const QString& projectName,
                                 const QString& configurationId);
    void startRun(const SuBuildArtifact& artifact);
    void startDebug(const SuDebugLaunchRequest& request);

    QToolBar* mToolBar { nullptr };
    QAction* mRunAction { nullptr };
    QAction* mDebugAction { nullptr };
    QAction* mRunConfigAction { nullptr };
    QAction* mDebugConfigAction { nullptr };
    QAction* mAttachAction { nullptr };
    QAction* mOpenFolderAction { nullptr };
    QAction* mCopyPathAction { nullptr };
    QAction* mRefreshAction { nullptr };
    QAction* mShowTestsAction { nullptr };
    QcwLambdaCommandHandler* mRunHandler { nullptr };
    SuBuildGate* mLaunchGate { nullptr };
};

QT_END_NAMESPACE
