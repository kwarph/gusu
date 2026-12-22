// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuBuildTypes.h"
#include "SuWindow.h"

#include <QList>
#include <QPointer>

QT_BEGIN_NAMESPACE

class QAction;
class QComboBox;
class QMenu;
class QToolBar;
class QToolButton;
class QcwLambdaCommandHandler;
class SuBuildGate;
class SuBuildService;
class SuDebugService;
class SuEditor;
class SuRunService;

/**
 * @class SuIdeWindow
 * @brief The language-neutral IDE window: Build/Run/Debug menus, main toolbar and history.
 *
 * @details An IDE profile subclasses this class and supplies only its policy: the perspective a
 * fresh window opens, the optional debug perspective, the Build Settings page group, and the
 * profile-specific commands and views it adds. Everything that is driven by services — Build,
 * Run, Debug, the configuration combo, the main tool bar, Back/Forward and edit-location
 * history — lives here, so a C/C++ and a Rust product do not duplicate it.
 *
 * The window never names a language: menu ids are SuIdeWindowActionIds, commands are the
 * service action ids, and the profile hooks decide the rest.
 */
class SuIdeWindow : public SuWindow
{
    Q_OBJECT

public:
    explicit SuIdeWindow(QWidget* parent = nullptr);

protected:
    void postSetupUi() override;
    void retranslateUi() override;

    /// The perspective a fresh (non-restored) window opens.
    virtual QLatin1String defaultPerspectiveType() const = 0;

    /// The perspective the Debug service switches to; empty when the profile has none yet.
    virtual QLatin1String debugPerspectiveType() const;

    /// Page group the Build Settings dialog lists (for example `cpp/build/systems/`).
    virtual QString buildSettingsPagePrefix() const = 0;

    /// Title used for a fresh window; the application display name by default.
    virtual QString windowTitleText() const;

    /// The active project's name, or empty; profile code (new-file targets) may need it.
    QString activeProjectName() const;

private:
    void updateWindowTitle();
    void rememberActiveEditor(SuEditor* editor);
    void connectCurrentViewTitle();
    void setupMainToolBar();

    void setupBuildMenu();
    void registerBuildCommands();
    void attachBuildService();
    void updateBuildActions();
    /// Suffixes the Configure/Build/Rebuild/Clean labels with the active configuration.
    void updateBuildCommandLabels();
    /// Fills the main tool bar's configuration combo for the active project.
    void refreshBuildConfigurationCombo();
    /// Opens the active project's build-system pages in their own dialog.
    void showBuildSettings();
    bool isBuildRunning() const;
    void startBuild(SuBuildAction action);
    void stopBuild();
    /// Shows a failed build start where the user cannot miss it: status bar, Build console when
    /// it exists, and a notification when the console could not be revealed.
    void reportBuildStartError(const QString& message, bool consoleHasMessage);

    void setupRunMenu();
    void registerRunCommands();
    void attachRunService();
    void updateRunActions();
    void runDefault();
    void startDefaultRun(const SuBuildArtifact& artifact);
    SuBuildGate* launchGate();
    void stopRuns();
    void refreshExecutables();

    void attachDebugService();
    void showDebugPerspective();

    bool mRetranslating { false };
    QToolBar* mMainToolBar { nullptr };
    QToolButton* mNewMenuButton { nullptr };
    QToolButton* mRecentMenuButton { nullptr };
    QMenu* mToolBarBackMenu { nullptr };
    QMenu* mToolBarForwardMenu { nullptr };

    QMenu* mBuildMenu { nullptr };
    QComboBox* mBuildConfigurationCombo { nullptr };
    QcwLambdaCommandHandler* mBuildSettingsHandler { nullptr };
    QcwLambdaCommandHandler* mConfigureHandler { nullptr };
    QcwLambdaCommandHandler* mBuildHandler { nullptr };
    QcwLambdaCommandHandler* mRebuildHandler { nullptr };
    QcwLambdaCommandHandler* mCleanHandler { nullptr };
    QcwLambdaCommandHandler* mStopHandler { nullptr };
    SuBuildService* mBuildService { nullptr };

    QMenu* mRunMenu { nullptr };
    QcwLambdaCommandHandler* mRunHandler { nullptr };
    QcwLambdaCommandHandler* mRunStopHandler { nullptr };
    QcwLambdaCommandHandler* mRefreshExecutablesHandler { nullptr };
    SuRunService* mRunService { nullptr };
    SuDebugService* mDebugService { nullptr };
    SuBuildGate* mLaunchGate { nullptr };
    QPointer<SuEditor> mLastActiveEditor;
    QMetaObject::Connection mEditorTitleConnection;
    QMetaObject::Connection mEditorDestroyedConnection;
    QMetaObject::Connection mProjectSelectionConnection;
    QList<QMetaObject::Connection> mFolderTabConnections;
    QList<QMetaObject::Connection> mFolderVisibilityConnections;
};

QT_END_NAMESPACE
