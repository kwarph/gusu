// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuWindow.h"

#include "SuAboutDialog.h"
#include "SuDiffService.h"
#include "SuHelp.h"
#include "SuEditorActionIds.h"
#include "SuFindInFilesService.h"
#include "SuIconNames.h"
#include "SuIcons.h"
#include "SuEditor.h"
#include "SuEditorService.h"
#include "SuEditorSettings.h"
#include "SuTextViewer.h"
#include "SuNavigateActionIds.h"
#include "SuNavigationHistory.h"
#include "SuProject.h"
#include "SuProjectCreatingDialog.h"
#include "SuProjectManager.h"
#include "SuProjectView.h"
#include "SuProcessStatusWidget.h"
#include "SuProcessViewTypes.h"
#include "SuPerspective.h"
#include "SuSelectionKeys.h"
#include "SuWorkspacePaths.h"
#include "SuServices.h"
#include "SuVcsActionIds.h"
#include "SuVcsChangesTarget.h"
#include "SuVcsCommandController.h"
#include "SuVcsDiffView.h"
#include "SuVcsHistoryTarget.h"
#include "SuVcsRepositoryController.h"
#include "SuVcsService.h"
#include "SuVcsViewTypes.h"
#include "SuWelcomePage.h"
#include "SuWindowActionIds.h"

#include <QcwCommand.h>
#include <QcwCommandRegistry.h>
#include <QcwContribution.h>
#include <QcwContributionRegistry.h>
#include <QcwLambdaCommandHandler.h>
#include <QcwNotification.h>
#include <QcwNotificationManager.h>
#include <QcwPluginManager.h>
#include <QcwSettings.h>
#include <QcwTabFolder.h>
#include <QcwTopicService.h>
#include <QcwWindowActionIds.h>
#include <QcwView.h>

#include <QAction>
#include <QApplication>
#include <QDragEnterEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QList>
#include <QMimeData>
#include <QPointer>
#include <QActionGroup>
#include <QDir>
#include <QLabel>
#include <QLayout>
#include <QFileDialog>
#include <QFileInfo>
#include <QKeySequence>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QSettings>
#include <QSignalBlocker>
#include <QStandardPaths>
#include <QStatusBar>
#include <QTimer>
#include <QUrl>

#include <functional>
#include <utility>

QT_BEGIN_NAMESPACE

namespace
{

constexpr int RecentFilesLimit = 10;
constexpr char RecentFilesKey[] = "gusu/editor/recentFiles";
constexpr char LastOpenDirectoryKey[] = "gusu/editor/lastOpenDirectory";

/// Reveals the VCS console. In a layout saved before the console existed, the view is inserted
/// into the bottom tool folder (anchored by Processes or Changes) on first use instead of staying
/// invisible until the user resets the perspective.
void revealVcsConsole(SuWindow* window)
{
    if (!window || window->revealViewOfType(QString(SuVcsViewTypes::Console)))
    {
        return;
    }

    auto* perspective = qobject_cast<SuPerspective*>(window->currentPerspective());
    if (!perspective)
    {
        return;
    }
    QcwView* view =
        perspective->ensureViewInFolder(QString(SuVcsViewTypes::Console), SuProcessViewTypes::Processes);
    if (!view)
    {
        view = perspective->ensureViewInFolder(QString(SuVcsViewTypes::Console), SuVcsViewTypes::Changes);
    }
    if (view)
    {
        window->revealView(view);
    }
}

QString normalizedFilePath(const QString& path)
{
    const QFileInfo info { path };
    if (!info.isFile())
    {
        return {};
    }

    return info.absoluteFilePath();
}

QStringList loadRecentFiles()
{
    const QSettings settings = QcwSettings::get();
    const QStringList stored = settings.value(QLatin1String { RecentFilesKey }).toStringList();

    QStringList files;
    for (const QString& path : stored)
    {
        const QString absolute = normalizedFilePath(path);
        if (absolute.isEmpty() || files.contains(absolute))
        {
            continue;
        }
        files.append(absolute);
    }
    return files;
}

void saveRecentFiles(const QStringList& files)
{
    QSettings settings = QcwSettings::get();
    settings.setValue(QLatin1String { RecentFilesKey }, files);
    settings.sync();
}

void addRecentFileToList(const QString& path)
{
    const QString absolute = normalizedFilePath(path);
    if (absolute.isEmpty())
    {
        return;
    }

    QStringList files = loadRecentFiles();
    files.removeAll(absolute);
    files.prepend(absolute);
    while (files.size() > RecentFilesLimit)
    {
        files.removeLast();
    }
    saveRecentFiles(files);
}

void forgetRecentFile(const QString& path)
{
    const QSettings settings = QcwSettings::get();
    QStringList files = settings.value(QLatin1String { RecentFilesKey }).toStringList();
    if (files.removeAll(path) > 0)
    {
        saveRecentFiles(files);
    }
}

/// Command metadata is re-registered on every language change. Keep an icon that a toolbar or
/// another caller attached to the existing catalogue entry; otherwise QCW would replace the
/// action's icon with the null icon carried by the newly built metadata.
void registerCommandKeepingIcon(QcwCommandRegistry* registry, QcwCommandInfo info)
{
    if (info.icon.isNull())
    {
        const auto existing = registry->command(info.id);
        if (existing && !existing->icon.isNull())
        {
            info.icon = existing->icon;
        }
    }
    registry->registerCommand(info);
}
} // namespace

class SuWindowPrivate
{
public:
    enum class VcsCommand
    {
        Diff,
        Log,
        Annotate,
        Stage,
        Unstage,
        Revert
    };

    enum class RepositoryCommand
    {
        Fetch,
        Pull,
        Push,
        MergeBranch,
        RebaseOnto,
        ContinueRebase,
        SkipRebase,
        AbortRebase,
        AbortMerge,
        ManageStashes,
        StashPop,
        RepositoryHistory,
        SwitchBranch,
        NewBranch,
        AmendCommit,
        ContinueOperation,
        AbortOperation,
        ManageTags
    };

    explicit SuWindowPrivate(SuWindow* interface);

    void setupNavigateMenu();
    void registerNavigateCommands();
    void connectNavigationHistory();
    void disconnectTopics();
    void trackCurrentEditor();
    void handleCurrentViewChangeForNavigation();
    void recordNavigationForEditor(SuEditor* editor);
    void recordNavigationFromPayload(const QVariantMap& payload, bool arrival);
    void recordCurrentEditorEdit();
    void jumpToNavigationEntry(const SuNavigationEntry& entry);
    void refreshNavigateListMenus();
    SuNavigationEntry entryForEditor(SuEditor* editor) const;

    void setupVcsMenu();
    void registerVcsCommands();
    void showChanges();
    void registerRepositoryCommands();
    /// Builds the Vcs > Pull Mode submenu once; it is inserted on every menu show because a
    /// contribution rebuild clears the menu.
    void setupVcsPullModeMenu();
    /// Puts the Vcs menu's Pull Mode submenu directly below Pull when a contribution rebuild
    /// removed it.
    void ensureVcsPullModeMenuPlaced();
    /// Builds one Pull Mode submenu: three exclusive modes plus the entry that drops the project
    /// override. @p contextPath answers the path whose repository the entries act on, and is read
    /// again every time an entry is triggered.
    QMenu*
    createPullModeMenu(const QString& objectPrefix, QWidget* parent, const std::function<QString()>& contextPath);
    /// Re-applies the current translations to @p menu's title and entries.
    void relabelPullModeMenu(QMenu* menu);
    /// Re-reads the strategy for @p contextPath and shows it on @p menu: disabled without a
    /// repository, one checked entry otherwise.
    void refreshPullModeMenu(QMenu* menu, const QString& contextPath);
    void applyVcsPullMode(const QString& contextPath, SuVcsPullMode mode, bool useWorkspaceDefault);
    /// The user-facing name of @p mode, the same wording the submenu uses.
    static QString pullModeLabel(SuVcsPullMode mode);
    void ensureVcsCommands();
    QString currentVcsPath() const;
    QString currentVcsContextPath() const;
    bool canRepositoryCommand(RepositoryCommand command);
    bool canRepositoryCommandOn(RepositoryCommand command, const QString& contextPath);
    void runRepositoryCommand(RepositoryCommand command);
    void runRepositoryCommandOn(RepositoryCommand command, const QString& contextPath);
    bool canVcsCommand(VcsCommand command);
    bool canVcsCommandOn(const QString& path, VcsCommand command);
    void runVcsCommand(VcsCommand command);
    void runVcsCommandOn(const QString& path, VcsCommand command);
    void updateVcsActions();
    void attachVcsContextMenus();
    void connectVcsEditorService();
    QList<QAction*> createVcsContextActions(QMenu* menu, const QString& path);
    void updateVcsContextActions(const QList<QAction*>& actions, const QString& path);
    void relabelVcsContextActions(const QList<QAction*>& actions);
    QString repositoryContextLabel(RepositoryCommand command) const;
    void relabelRepositoryContextMenu(QMenu* menu);

    void registerOpenFileCommand();
    void registerCompareFilesCommand();
    void registerNewProjectCommand();
    void registerNewItemCommands();
    void registerSaveAllCommand();
    void registerEditorCommands();
    void registerFindInFilesCommand();
    void registerHelpCommands();
    void retranslateCommands();
    void applyBuiltinIcons();
    void showNewProjectDialog();
    void showOpenFileDialog();
    void showCompareFilesDialog();
    void openRecentFile(const QString& path);
    void ensureFileMenu();
    void ensureNewMenu();
    void populateRecentMenu();
    void rememberRecentFile(const QString& path);

public:
    SuWindow* owner;

    QMenu* newMenu { nullptr };
    QMenu* recentMenu { nullptr };
    QAction* clearRecentAction { nullptr };
    QLabel* workspaceLabel { nullptr };
    QcwCommandHandler* findInFilesHandler { nullptr };
    SuWelcomePage* welcomePage { nullptr };

    QMenu* navigateMenu { nullptr };
    QMenu* recentVisitedMenu { nullptr };
    QMenu* recentEditsMenu { nullptr };
    SuNavigationHistory* navigationHistory { nullptr };
    QTimer* editTimer { nullptr };
    QMetaObject::Connection editConnection;
    /// The editor last seen as the current view; Back/Forward updates its entry with the caret
    /// the user is leaving before the current view changes.
    QPointer<SuEditor> navigationEditor;
    /// The editor whose textChanged started the debounce; the caret may have moved on by the
    /// time the timer fires, and switching tabs must not attribute the edit to the new file.
    QPointer<SuEditor> editSource;
    /// True while a history entry is being replayed: the editor topics and the current-view
    /// change that the replay causes must not rewrite the history being walked.
    bool replayingNavigation { false };
    /// A newly activated editor's location is provisional for one event-loop turn. When a
    /// navigation targets that editor in the same turn (Open Declaration, a Problems/Search
    /// hit), its arrival replaces the provisional activation instead of leaving an extra
    /// "target file, line 1" entry behind, mirroring the reference IDE's markEditor() workaround.
    bool navigationActivationPending { false };
    QcwLambdaCommandHandler* backHandler { nullptr };
    QcwLambdaCommandHandler* vimModeHandler { nullptr };
    QcwLambdaCommandHandler* wordWrapHandler { nullptr };
    QcwLambdaCommandHandler* whitespaceHandler { nullptr };
    QcwLambdaCommandHandler* forwardHandler { nullptr };
    QcwLambdaCommandHandler* previousEditHandler { nullptr };
    QcwLambdaCommandHandler* nextEditHandler { nullptr };
    bool navigationWired { false };

    QMenu* vcsMenu { nullptr };
    /// Vcs > Pull Mode: three mutually exclusive modes plus "Use Workspace Default", which clears
    /// this project's override. The value itself lives in the project settings file. The project
    /// context menu builds a second instance of the same shape (see createPullModeMenu()).
    QMenu* vcsPullModeMenu { nullptr };
    QcwLambdaCommandHandler* showChangesHandler { nullptr };
    SuVcsCommandController* vcsCommands { nullptr };
    SuVcsRepositoryController* vcsRepositoryCommands { nullptr };
    QList<QcwLambdaCommandHandler*> vcsFileHandlers;
    QList<QcwLambdaCommandHandler*> vcsRepositoryHandlers;
    QList<QPointer<QcwView>> vcsAttached;
    bool closing { false };
    bool vcsConnected { false };
    bool vcsEditorConnected { false };
    /// True while the command registration helpers refresh their labels for a new language
    /// without creating duplicate handlers or contributions.
    bool metadataOnly { false };
};

// -----------------------------------------------------------------------------

SuWindow::SuWindow(QWidget* parent) :
    QcwWindow { parent }, impl { new SuWindowPrivate { this } }
{
    qApp->installEventFilter(this);

    impl->registerOpenFileCommand();
    impl->registerCompareFilesCommand();
    impl->registerNewProjectCommand();
    impl->registerNewItemCommands();
    impl->registerSaveAllCommand();
    impl->registerEditorCommands();
    impl->registerFindInFilesCommand();
    impl->registerHelpCommands();
    impl->applyBuiltinIcons();

    // Fix the icons of built-in commands that QCW leaves without one and the gusu Help command.
    // A command re-registration (language change) refreshes icons from command metadata, so
    // run after the framework's own commandsChanged slot.
    connect(commandRegistry, &QcwCommandRegistry::commandsChanged, this, [this]()
    {
        impl->applyBuiltinIcons();
    });

    // The workspace belongs immediately left of the Perspective toolbar: everything else in
    // that corner is framework state, and the workspace is the scope it applies to. The
    // status bar is built by QcwWindow (spacer, view status, separator, toolbar), so the new
    // label goes in front of the toolbar, after the separator.
    auto* workspaceLabel = new QLabel { statusBar() };
    impl->workspaceLabel = workspaceLabel;
    workspaceLabel->setObjectName(QStringLiteral("workspaceStatusLabel"));
    const QString workspace = SuProjectManager::instance()->workspaceName();
    workspaceLabel->setText(workspace.isEmpty() ? tr("Workspace") : tr("Workspace [%1]").arg(workspace));
    if (!workspace.isEmpty())
    {
        workspaceLabel->setToolTip(SuWorkspacePaths::pathFor(workspace));
    }
    workspaceLabel->setContentsMargins(6, 0, 6, 0);
    // QStatusBar's layout also carries its message area, so the permanent-widget index in
    // front of the toolbar is one less than the last layout item.
    const int toolBarIndex = statusBar()->layout() ? statusBar()->layout()->count() - 1 : 0;

    auto index = statusBar()->insertPermanentWidget(qMax(0, toolBarIndex), workspaceLabel);

    QFrame* line = new QFrame();
    line->setFrameShape(QFrame::VLine);
    line->setFrameShadow(QFrame::Sunken);
    line->setFixedHeight(20);
    statusBar()->insertPermanentWidget(index, line);

    // Both process indicators are permanent, not view status widgets: they stay visible while
    // the user edits and even while their process family is empty. Language servers are
    // long-running and have no progress to show, so they get their own count-only widget; the
    // other kinds keep the label/count plus busy bar.
    const auto showProcesses = [this]()
    {
        if (auto* view = revealViewOfType(QString(SuProcessViewTypes::Processes)))
        {
            view->setFocus();
        }
    };
    const int processIndex = statusBar()->layout() ? statusBar()->layout()->count() - 1 : 0;
    auto* languageServerStatus = new SuProcessStatusWidget { SuProcessStatusWidget::Mode::LanguageServers, statusBar() };
    connect(languageServerStatus, &SuProcessStatusWidget::activated, this, showProcesses);
    statusBar()->insertPermanentWidget(qMax(0, processIndex), languageServerStatus);

    auto* processStatus = new SuProcessStatusWidget { statusBar() };
    connect(processStatus, &SuProcessStatusWidget::activated, this, showProcesses);
    statusBar()->insertPermanentWidget(qMax(0, processIndex + 1), processStatus);

    line = new QFrame();
    line->setFrameShape(QFrame::VLine);
    line->setFrameShadow(QFrame::Sunken);
    line->setFixedHeight(20);
    statusBar()->insertPermanentWidget(processIndex, line);

    impl->newMenu = new QMenu { tr("New"), this };
    registeredMenus().insert(QString(SuWindowActionIds::NewMenu), impl->newMenu);

    impl->recentMenu = new QMenu { tr("Open Recent Files"), this };
    impl->recentMenu->setObjectName(QString(SuWindowActionIds::OpenRecentMenu));
    registeredMenus().insert(QString(SuWindowActionIds::OpenRecentMenu), impl->recentMenu);

    impl->clearRecentAction = new QAction { tr("Clear History"), this };
    impl->clearRecentAction->setObjectName(QString(SuWindowActionIds::ClearRecentFiles));
    impl->clearRecentAction->setStatusTip(tr("Remove every file from the Open Recent Files list"));

    connect(impl->clearRecentAction, &QAction::triggered, this, [this]()
    {
        saveRecentFiles({});
        impl->populateRecentMenu();
    });

    connect(impl->recentMenu, &QMenu::aboutToShow, this, [this]()
    {
        impl->populateRecentMenu();
    });

    if (auto* fileMenu = menu(QcwWindowActionIds::MenuFile))
    {
        // QcwWindow rebuilds the File menu from contributions; Open Recent Files and the New
        // submenu are application extensions and are re-attached just before the menu is shown.
        connect(fileMenu, &QMenu::aboutToShow, this, [this]()
        {
            impl->ensureFileMenu();
        });
    }

    if (auto* service = SuServices::get<SuEditorService>())
    {
        connect(service, &SuEditorService::fileOpened, this, [this](const QString& path)
        {
            impl->rememberRecentFile(path);
        });
    }

    // The Vcs and Navigate menus are window-level because the services behind them are not
    // language- or project-specific. Derived windows insert their own menus around these.
    impl->setupVcsMenu();
    impl->setupNavigateMenu();

    impl->editTimer = new QTimer { this };
    impl->editTimer->setSingleShot(true);
    impl->editTimer->setInterval(300);
    QObject::connect(impl->editTimer, &QTimer::timeout, this, [this]()
    {
        impl->recordCurrentEditorEdit();
    });

    QObject::connect(this, &QcwWindow::currentViewChanged, this, [this](QcwView*)
    {
        impl->updateVcsActions();
        impl->attachVcsContextMenus();
    });

    // QcwWorkbench calls setupUi() before trackWindow()/setWorkbench(), so the topic service is
    // not reachable from postSetupUi() yet. Try again once the window is tracked.
    QTimer::singleShot(0, this, [this]()
    {
        impl->ensureVcsCommands();
        impl->connectVcsEditorService();
        impl->attachVcsContextMenus();
        impl->updateVcsActions();
        impl->connectNavigationHistory();
    });
}

SuWindow::~SuWindow()
{
    // QcwWindow emits currentViewChanged while its base destructor tears the views down; the
    // Vcs context-menu hook walks allViews() then, where a view pointer may already be dangling.
    impl->closing = true;
    QObject::disconnect(this, &QcwWindow::currentViewChanged, this, nullptr);
    qApp->removeEventFilter(this);
    // QcwWindow's destructor tears the views down after this class is gone. Editor hideEvent()
    // publishes SelectionTopic then, so the topic handlers (which capture SuWindowPrivate) must
    // not outlive impl.
    impl->disconnectTopics();

    delete impl;
}

QMenu* SuWindow::newMenu() const
{
    return impl->newMenu;
}

QStringList SuWindow::recentFiles() const
{
    return loadRecentFiles();
}

void SuWindow::openRecentFile(const QString& path)
{
    impl->openRecentFile(path);
}

QString SuWindow::welcomeSummary() const
{
    return {};
}

void SuWindow::postSetupUi()
{
    QcwWindow::postSetupUi();

    // restoreStateFromFile() rebuilds the shared folder from the saved XML with a plain
    // QcwTabFolder, so it does not carry the product placeholder createSharedFolder() installs.
    // Put the welcome page back for a restored window whose shared folder has no tabs.
    if (QcwTabFolder* shared = sharedFolder())
    {
        if (!qobject_cast<SuWelcomePage*>(shared->placeholder()))
        {
            auto* welcome = new SuWelcomePage { this, shared };
            shared->setPlaceholder(welcome);
            impl->welcomePage = welcome;
        }
    }

    impl->ensureVcsCommands();
    impl->connectVcsEditorService();
    impl->attachVcsContextMenus();
    impl->updateVcsActions();
}

void SuWindow::retranslateUi()
{
    QcwWindow::retranslateUi();

    impl->newMenu->setTitle(tr("New"));
    impl->recentMenu->setTitle(tr("Open Recent Files"));
    impl->clearRecentAction->setText(tr("Clear History"));
    impl->clearRecentAction->setStatusTip(tr("Remove every file from the Open Recent Files list"));

    if (impl->workspaceLabel)
    {
        const QString workspace = SuProjectManager::instance()->workspaceName();
        impl->workspaceLabel->setText(workspace.isEmpty() ? tr("Workspace") : tr("Workspace [%1]").arg(workspace));
    }
    if (impl->navigateMenu)
    {
        impl->navigateMenu->setTitle(tr("&Navigate"));
    }
    if (impl->recentVisitedMenu)
    {
        impl->recentVisitedMenu->setTitle(tr("Recently &Visited"));
    }
    if (impl->recentEditsMenu)
    {
        impl->recentEditsMenu->setTitle(tr("Recent &Edits"));
    }
    if (impl->vcsMenu)
    {
        impl->vcsMenu->setTitle(tr("&Vcs"));
    }
    if (impl->vcsPullModeMenu)
    {
        impl->relabelPullModeMenu(impl->vcsPullModeMenu);
    }

    impl->retranslateCommands();
    impl->applyBuiltinIcons();

    if (impl->welcomePage)
    {
        impl->welcomePage->retranslateUi();
    }
}

QMenu* SuWindow::navigateMenu() const
{
    return impl->navigateMenu;
}

SuNavigationHistory* SuWindow::navigationHistory() const
{
    return impl->navigationHistory;
}

void SuWindowPrivate::registerOpenFileCommand()
{
    QcwCommandInfo info;
    info.id = QString(SuWindowActionIds::OpenFileCommand);
    info.category = QString(QcwWindowActionIds::MenuFile);
    info.label = SuWindow::tr("&Open File...");
    info.description = SuWindow::tr("Open a file in a new editor tab");
    info.defaultShortcut = QKeySequence::Open;
    registerCommandKeepingIcon(commandRegistry, info);

    if (!metadataOnly)
    {
        QcwContribution contribution;
        contribution.id = QString(SuWindowActionIds::OpenFileContribution);
        contribution.target = QString(QcwWindowActionIds::MenuFile);
        contribution.commandId = QString(SuWindowActionIds::OpenFileCommand);
        contribution.groupId = QStringLiteral("file-open");
        contribution.before = QStringLiteral("File/openAppDir");
        contributionRegistry->registerContribution(contribution);

        auto* handler = new QcwLambdaCommandHandler { owner };
        handler->onExecute([this](const QVariantMap&)
        {
            showOpenFileDialog();
        });
        handler->onEnabled([]()
        {
            return SuServices::get<SuEditorService>() != nullptr;
        });

        owner->registerHandler(QString(SuWindowActionIds::OpenFileCommand), handler);
    }
}

void SuWindowPrivate::registerCompareFilesCommand()
{
    QcwCommandInfo info;
    info.id = QString(SuWindowActionIds::CompareWith);
    info.category = QString(QcwWindowActionIds::MenuFile);
    info.label = SuWindow::tr("Compare Files...");
    info.description = SuWindow::tr("Show two files side by side in a read-only diff");
    info.icon = SuIcons::icon(SuIconNames::Diff);
    registerCommandKeepingIcon(commandRegistry, info);

    if (!metadataOnly)
    {
        QcwContribution contribution;
        contribution.id = QString(SuWindowActionIds::CompareWithContribution);
        contribution.target = QString(QcwWindowActionIds::MenuFile);
        contribution.commandId = QString(SuWindowActionIds::CompareWith);
        contribution.groupId = QStringLiteral("file-compare");
        contribution.before = QStringLiteral("File/openAppDir");
        contributionRegistry->registerContribution(contribution);

        auto* handler = new QcwLambdaCommandHandler { owner };
        handler->onExecute([this](const QVariantMap&)
        {
            showCompareFilesDialog();
        });

        handler->onEnabled([]()
        {
            return SuServices::get<SuDiffService>() != nullptr;
        });

        owner->registerHandler(QString(SuWindowActionIds::CompareWith), handler);
    }
}

QcwTabFolder* SuWindow::createSharedFolder()
{
    auto* folder = new QcwTabFolder { this };
    auto* welcome = new SuWelcomePage { this, folder };
    folder->setPlaceholder(welcome);
    impl->welcomePage = welcome;
    return folder;
}

bool SuWindow::eventFilter(QObject* watched, QEvent* event)
{
    const QEvent::Type type = event->type();
    if (type != QEvent::DragEnter && type != QEvent::DragMove && type != QEvent::Drop)
    {
        return QcwWindow::eventFilter(watched, event);
    }

    auto* widget = qobject_cast<QWidget*>(watched);
    if (!widget || !isAncestorOf(widget))
    {
        return QcwWindow::eventFilter(watched, event);
    }

    auto* dropEvent = static_cast<QDropEvent*>(event);
    const QMimeData* mimeData = dropEvent->mimeData();
    if (!mimeData || !mimeData->hasUrls())
    {
        return QcwWindow::eventFilter(watched, event);
    }

    QStringList files;
    for (const QUrl& url : mimeData->urls())
    {
        if (!url.isLocalFile())
        {
            continue;
        }
        const QString path = url.toLocalFile();
        if (QFileInfo { path }.isFile())
        {
            files.append(path);
        }
    }
    if (files.isEmpty())
    {
        return QcwWindow::eventFilter(watched, event);
    }

    // A drop on the project tree belongs to its own import/move handler; only the shared editor
    // area and an editor view open the dropped files.
    bool editorTarget = false;
    QcwTabFolder* shared = sharedFolder();
    for (QWidget* ancestor = widget; ancestor; ancestor = ancestor->parentWidget())
    {
        if (qobject_cast<SuProjectView*>(ancestor))
        {
            return false;
        }
        if (ancestor == shared || qobject_cast<SuEditor*>(ancestor))
        {
            editorTarget = true;
            break;
        }
    }
    auto* service = SuServices::get<SuEditorService>();
    if (!editorTarget || !service)
    {
        return QcwWindow::eventFilter(watched, event);
    }

    dropEvent->setDropAction(Qt::CopyAction);
    dropEvent->accept();
    if (type == QEvent::Drop)
    {
        for (const QString& file : files)
        {
            service->openFile(this, file);
        }
    }
    return true;
}

void SuWindowPrivate::registerNewProjectCommand()
{
    QcwCommandInfo info;
    info.id = QString(SuWindowActionIds::NewProjectCommand);
    info.category = QString(QcwWindowActionIds::MenuFile);
    info.label = SuWindow::tr("Project...");
    info.description = SuWindow::tr("Create a new project or add an existing project to this workspace");
    info.defaultShortcut = QKeySequence { QStringLiteral("Ctrl+Shift+N") };
    registerCommandKeepingIcon(commandRegistry, info);

    if (!metadataOnly)
    {
        QcwContribution contribution;
        contribution.id = QString(SuWindowActionIds::NewProjectContribution);
        contribution.target = QString(SuWindowActionIds::NewMenu);
        contribution.commandId = QString(SuWindowActionIds::NewProjectCommand);
        contribution.groupId = QStringLiteral("file-new");
        contributionRegistry->registerContribution(contribution);

        auto* handler = new QcwLambdaCommandHandler { owner };
        handler->onExecute([this](const QVariantMap&)
        {
            showNewProjectDialog();
        });
        owner->registerHandler(QString(SuWindowActionIds::NewProjectCommand), handler);
    }
}

void SuWindowPrivate::registerHelpCommands()
{
    QcwCommandInfo info;
    info.id = QString(SuWindowActionIds::UserManualCommand);
    info.category = QString(QcwWindowActionIds::MenuHelp);
    info.label = SuWindow::tr("User Manual");
    info.description = SuWindow::tr("Open the gusu user manual");
    info.defaultShortcut = QKeySequence::HelpContents;
    info.icon = SuIcons::icon(SuIconNames::HelpManual);
    registerCommandKeepingIcon(commandRegistry, info);

    if (!metadataOnly)
    {
        QcwContribution contribution;
        contribution.id = QString(SuWindowActionIds::UserManualContribution);
        contribution.target = QString(QcwWindowActionIds::MenuHelp);
        contribution.commandId = QString(SuWindowActionIds::UserManualCommand);
        contribution.groupId = QStringLiteral("help-manual");
        contribution.before = QStringLiteral("Help/about");
        contributionRegistry->registerContribution(contribution);

        auto* manual = new QcwLambdaCommandHandler { owner };
        manual->onExecute([this](const QVariantMap&)
        {
            SuHelp::openUserManual(owner);
        });
        owner->registerHandler(QString(SuWindowActionIds::UserManualCommand), manual);

        auto* about = new QcwLambdaCommandHandler { owner };
        about->onExecute([this](const QVariantMap&)
        {
            SuAboutDialog dialog { owner, SuAboutDialog::Tab::About };
            dialog.exec();
        });
        owner->registerHandler(QString(QcwWindowActionIds::ActionAbout), about);

        auto* aboutPlugins = new QcwLambdaCommandHandler { owner };
        aboutPlugins->onExecute([this](const QVariantMap&)
        {
            SuAboutDialog dialog { owner, SuAboutDialog::Tab::Plugins };
            dialog.exec();
        });
        owner->registerHandler(QString(QcwWindowActionIds::ActionAboutPlugins), aboutPlugins);
    }
}

void SuWindowPrivate::applyBuiltinIcons()
{
    struct Entry
    {
        QLatin1String command;
        QLatin1String icon;
    };
    const Entry entries[] = {
        { QcwWindowActionIds::ActionSave, SuIconNames::Save },
        { QcwWindowActionIds::ActionSaveAs, SuIconNames::SaveAs },
        { QcwWindowActionIds::ActionSaveAll, SuIconNames::SaveAll },
        { QcwWindowActionIds::ActionAbout, SuIconNames::HelpAbout },
        { QcwWindowActionIds::ActionAboutPlugins, SuIconNames::HelpAboutPlugins },
        { SuWindowActionIds::UserManualCommand, SuIconNames::HelpManual },
    };

    for (const Entry& entry : entries)
    {
        if (QAction* action = owner->commandAction(QString(entry.command)))
        {
            action->setIcon(SuIcons::icon(entry.icon));
        }
    }
}

void SuWindowPrivate::retranslateCommands()
{
    metadataOnly = true;
    registerOpenFileCommand();
    registerCompareFilesCommand();
    registerNewProjectCommand();
    registerNewItemCommands();
    registerEditorCommands();
    registerFindInFilesCommand();
    registerHelpCommands();
    registerNavigateCommands();
    registerVcsCommands();
    metadataOnly = false;
}

void SuWindowPrivate::registerSaveAllCommand()
{
    auto* handler = new QcwLambdaCommandHandler { owner };
    handler->onExecute([this](const QVariantMap&)
    {
        auto* service = SuServices::get<SuEditorService>();
        if (!service)
        {
            return;
        }

        QStringList failures;
        service->saveAll(&failures);
        if (!failures.isEmpty())
        {
            QMessageBox::warning(owner, SuWindow::tr("Save All"), failures.join(QLatin1Char('\n')));
        }
    });

    owner->registerHandler(QString(QcwWindowActionIds::ActionSaveAll), handler);
}

void SuWindowPrivate::registerEditorCommands()
{
    // The commands are generic editor commands: the metadata and the Edit-menu entries live
    // here, while the handler comes from the current view. A generic editor supplies none, so
    // the action stays greyed out there; the C++ editor supplies the definition handler.
    QcwCommandInfo info;
    info.id = QString(SuEditorActionIds::GoToDefinition);
    info.category = QString(QcwWindowActionIds::MenuEdit);
    info.label = SuWindow::tr("Go to &Definition");
    info.description = SuWindow::tr("Open the definition of the symbol under the cursor");
    info.defaultShortcut = QKeySequence { Qt::Key_F12 };
    registerCommandKeepingIcon(commandRegistry, info);

    QcwContribution contribution;
    contribution.id = QString(SuEditorActionIds::GoToDefinition);
    contribution.target = QString(QcwWindowActionIds::MenuEdit);
    contribution.commandId = QString(SuEditorActionIds::GoToDefinition);
    contribution.groupId = QStringLiteral("navigation");
    contributionRegistry->registerContribution(contribution);

    QcwCommandInfo referencesInfo;
    referencesInfo.id = QString(SuEditorActionIds::FindReferences);
    referencesInfo.category = QString(QcwWindowActionIds::MenuEdit);
    referencesInfo.label = SuWindow::tr("Find &References");
    referencesInfo.description = SuWindow::tr("Show the references of the symbol under the cursor");
    referencesInfo.defaultShortcut = QKeySequence { QStringLiteral("Shift+F12") };
    registerCommandKeepingIcon(commandRegistry, referencesInfo);

    // The same group as Go to Definition and explicitly after it, so the two navigations stay
    // adjacent without a separator and the completion entry keeps its own group below.
    QcwContribution referencesContribution;
    referencesContribution.id = QString(SuEditorActionIds::FindReferences);
    referencesContribution.target = QString(QcwWindowActionIds::MenuEdit);
    referencesContribution.commandId = QString(SuEditorActionIds::FindReferences);
    referencesContribution.groupId = QStringLiteral("navigation");
    referencesContribution.after = QString(SuEditorActionIds::GoToDefinition);
    contributionRegistry->registerContribution(referencesContribution);

    QcwCommandInfo typeHierarchyInfo;
    typeHierarchyInfo.id = QString(SuEditorActionIds::TypeHierarchy);
    typeHierarchyInfo.category = QString(QcwWindowActionIds::MenuEdit);
    typeHierarchyInfo.label = SuWindow::tr("Open Type &Hierarchy");
    typeHierarchyInfo.description = SuWindow::tr("Show the supertypes and subtypes of the type under the cursor");
    typeHierarchyInfo.defaultShortcut = QKeySequence { Qt::Key_F4 };
    registerCommandKeepingIcon(commandRegistry, typeHierarchyInfo);

    QcwContribution typeHierarchyContribution;
    typeHierarchyContribution.id = QString(SuEditorActionIds::TypeHierarchy);
    typeHierarchyContribution.target = QString(QcwWindowActionIds::MenuEdit);
    typeHierarchyContribution.commandId = QString(SuEditorActionIds::TypeHierarchy);
    typeHierarchyContribution.groupId = QStringLiteral("navigation");
    typeHierarchyContribution.after = QString(SuEditorActionIds::FindReferences);
    contributionRegistry->registerContribution(typeHierarchyContribution);

    QcwCommandInfo completionInfo;
    completionInfo.id = QString(SuEditorActionIds::Completion);
    completionInfo.category = QString(QcwWindowActionIds::MenuEdit);
    completionInfo.label = SuWindow::tr("&Completion");
    completionInfo.description = SuWindow::tr("Show completion candidates for the text under the cursor");
    completionInfo.defaultShortcut = QKeySequence { QStringLiteral("Ctrl+Shift+Space") };
    registerCommandKeepingIcon(commandRegistry, completionInfo);

    QcwContribution completionContribution;
    completionContribution.id = QString(SuEditorActionIds::Completion);
    completionContribution.target = QString(QcwWindowActionIds::MenuEdit);
    completionContribution.commandId = QString(SuEditorActionIds::Completion);
    completionContribution.groupId = QStringLiteral("completion");
    contributionRegistry->registerContribution(completionContribution);

    QcwCommandInfo renameInfo;
    renameInfo.id = QString(SuEditorActionIds::Rename);
    renameInfo.category = QString(QcwWindowActionIds::MenuEdit);
    renameInfo.label = SuWindow::tr("&Rename Symbol");
    renameInfo.description = SuWindow::tr("Rename the symbol under the cursor");
    renameInfo.defaultShortcut = QKeySequence { Qt::Key_F2 };
    registerCommandKeepingIcon(commandRegistry, renameInfo);

    QcwContribution renameContribution;
    renameContribution.id = QString(SuEditorActionIds::Rename);
    renameContribution.target = QString(QcwWindowActionIds::MenuEdit);
    renameContribution.commandId = QString(SuEditorActionIds::Rename);
    renameContribution.groupId = QStringLiteral("refactor");
    renameContribution.after = QString(SuEditorActionIds::FindReferences);
    contributionRegistry->registerContribution(renameContribution);

    QcwCommandInfo codeActionsInfo;
    codeActionsInfo.id = QString(SuEditorActionIds::CodeActions);
    codeActionsInfo.category = QString(QcwWindowActionIds::MenuEdit);
    codeActionsInfo.label = SuWindow::tr("Code &Actions...");
    codeActionsInfo.description = SuWindow::tr("Show quick fixes and refactors for the cursor position");
    codeActionsInfo.defaultShortcut = QKeySequence { QStringLiteral("Ctrl+.") };
    registerCommandKeepingIcon(commandRegistry, codeActionsInfo);

    QcwContribution codeActionsContribution;
    codeActionsContribution.id = QString(SuEditorActionIds::CodeActions);
    codeActionsContribution.target = QString(QcwWindowActionIds::MenuEdit);
    codeActionsContribution.commandId = QString(SuEditorActionIds::CodeActions);
    codeActionsContribution.groupId = QStringLiteral("refactor");
    codeActionsContribution.after = QString(SuEditorActionIds::Rename);
    contributionRegistry->registerContribution(codeActionsContribution);

    QcwCommandInfo formatInfo;
    formatInfo.id = QString(SuEditorActionIds::Format);
    formatInfo.category = QString(QcwWindowActionIds::MenuEdit);
    formatInfo.label = SuWindow::tr("&Format");
    formatInfo.description = SuWindow::tr("Format the selection, or the whole document when there is no selection");
    formatInfo.defaultShortcut = QKeySequence { QStringLiteral("Ctrl+Shift+I") };
    registerCommandKeepingIcon(commandRegistry, formatInfo);

    QcwContribution formatContribution;
    formatContribution.id = QString(SuEditorActionIds::Format);
    formatContribution.target = QString(QcwWindowActionIds::MenuEdit);
    formatContribution.commandId = QString(SuEditorActionIds::Format);
    formatContribution.groupId = QStringLiteral("formatting");
    formatContribution.after = QString(SuEditorActionIds::Completion);
    contributionRegistry->registerContribution(formatContribution);

    QcwCommandInfo foldAllInfo;
    foldAllInfo.id = QString(SuEditorActionIds::FoldAll);
    foldAllInfo.category = QString(QcwWindowActionIds::MenuEdit);
    foldAllInfo.label = SuWindow::tr("Fold &All");
    foldAllInfo.description = SuWindow::tr("Collapse every foldable region in the current editor");
    registerCommandKeepingIcon(commandRegistry, foldAllInfo);

    QcwContribution foldAllContribution;
    foldAllContribution.id = QString(SuEditorActionIds::FoldAll);
    foldAllContribution.target = QString(QcwWindowActionIds::MenuEdit);
    foldAllContribution.commandId = QString(SuEditorActionIds::FoldAll);
    foldAllContribution.groupId = QStringLiteral("folding");
    foldAllContribution.after = QString(SuEditorActionIds::Format);
    contributionRegistry->registerContribution(foldAllContribution);

    QcwCommandInfo unfoldAllInfo;
    unfoldAllInfo.id = QString(SuEditorActionIds::UnfoldAll);
    unfoldAllInfo.category = QString(QcwWindowActionIds::MenuEdit);
    unfoldAllInfo.label = SuWindow::tr("&Unfold All");
    unfoldAllInfo.description = SuWindow::tr("Expand every collapsed region in the current editor");
    registerCommandKeepingIcon(commandRegistry, unfoldAllInfo);

    QcwContribution unfoldAllContribution;
    unfoldAllContribution.id = QString(SuEditorActionIds::UnfoldAll);
    unfoldAllContribution.target = QString(QcwWindowActionIds::MenuEdit);
    unfoldAllContribution.commandId = QString(SuEditorActionIds::UnfoldAll);
    unfoldAllContribution.groupId = QStringLiteral("folding");
    unfoldAllContribution.after = QString(SuEditorActionIds::FoldAll);
    contributionRegistry->registerContribution(unfoldAllContribution);

    QcwCommandInfo foldCommentsInfo;
    foldCommentsInfo.id = QString(SuEditorActionIds::FoldComments);
    foldCommentsInfo.category = QString(QcwWindowActionIds::MenuEdit);
    foldCommentsInfo.label = SuWindow::tr("Fold All &Comments");
    foldCommentsInfo.description =
        SuWindow::tr("Collapse comment paragraphs and block comments, leaving code folds unchanged");
    registerCommandKeepingIcon(commandRegistry, foldCommentsInfo);

    QcwContribution foldCommentsContribution;
    foldCommentsContribution.id = QString(SuEditorActionIds::FoldComments);
    foldCommentsContribution.target = QString(QcwWindowActionIds::MenuEdit);
    foldCommentsContribution.commandId = QString(SuEditorActionIds::FoldComments);
    foldCommentsContribution.groupId = QStringLiteral("folding");
    foldCommentsContribution.after = QString(SuEditorActionIds::UnfoldAll);
    contributionRegistry->registerContribution(foldCommentsContribution);

    QcwCommandInfo unfoldCommentsInfo;
    unfoldCommentsInfo.id = QString(SuEditorActionIds::UnfoldComments);
    unfoldCommentsInfo.category = QString(QcwWindowActionIds::MenuEdit);
    unfoldCommentsInfo.label = SuWindow::tr("Unfold All C&omments");
    unfoldCommentsInfo.description =
        SuWindow::tr("Expand comment paragraphs and block comments, leaving code folds unchanged");
    registerCommandKeepingIcon(commandRegistry, unfoldCommentsInfo);

    QcwContribution unfoldCommentsContribution;
    unfoldCommentsContribution.id = QString(SuEditorActionIds::UnfoldComments);
    unfoldCommentsContribution.target = QString(QcwWindowActionIds::MenuEdit);
    unfoldCommentsContribution.commandId = QString(SuEditorActionIds::UnfoldComments);
    unfoldCommentsContribution.groupId = QStringLiteral("folding");
    unfoldCommentsContribution.after = QString(SuEditorActionIds::FoldComments);
    contributionRegistry->registerContribution(unfoldCommentsContribution);

    QcwCommandInfo expandInfo;
    expandInfo.id = QString(SuEditorActionIds::ExpandSelection);
    expandInfo.category = QString(QcwWindowActionIds::MenuEdit);
    expandInfo.label = SuWindow::tr("E&xpand Selection");
    expandInfo.description = SuWindow::tr("Enlarge the selection to the next syntax node");
    expandInfo.defaultShortcut = QKeySequence { QStringLiteral("Shift+Alt+Right") };
    registerCommandKeepingIcon(commandRegistry, expandInfo);

    QcwContribution expandContribution;
    expandContribution.id = QString(SuEditorActionIds::ExpandSelection);
    expandContribution.target = QString(QcwWindowActionIds::MenuEdit);
    expandContribution.commandId = QString(SuEditorActionIds::ExpandSelection);
    expandContribution.groupId = QStringLiteral("selection");
    expandContribution.after = QString(SuEditorActionIds::UnfoldComments);
    contributionRegistry->registerContribution(expandContribution);

    QcwCommandInfo shrinkInfo;
    shrinkInfo.id = QString(SuEditorActionIds::ShrinkSelection);
    shrinkInfo.category = QString(QcwWindowActionIds::MenuEdit);
    shrinkInfo.label = SuWindow::tr("S&hrink Selection");
    shrinkInfo.description = SuWindow::tr("Undo one Expand Selection step");
    shrinkInfo.defaultShortcut = QKeySequence { QStringLiteral("Shift+Alt+Left") };
    registerCommandKeepingIcon(commandRegistry, shrinkInfo);

    QcwContribution shrinkContribution;
    shrinkContribution.id = QString(SuEditorActionIds::ShrinkSelection);
    shrinkContribution.target = QString(QcwWindowActionIds::MenuEdit);
    shrinkContribution.commandId = QString(SuEditorActionIds::ShrinkSelection);
    shrinkContribution.groupId = QStringLiteral("selection");
    shrinkContribution.before = QString(SuEditorActionIds::ExpandSelection);
    contributionRegistry->registerContribution(shrinkContribution);

    QcwCommandInfo nextProblemInfo;
    nextProblemInfo.id = QString(SuEditorActionIds::NextProblem);
    nextProblemInfo.category = QString(QcwWindowActionIds::MenuEdit);
    nextProblemInfo.label = SuWindow::tr("&Next Problem");
    nextProblemInfo.description = SuWindow::tr("Move to the next problem in the current file");
    nextProblemInfo.defaultShortcut = QKeySequence { QStringLiteral("F8") };
    registerCommandKeepingIcon(commandRegistry, nextProblemInfo);

    QcwContribution nextProblemContribution;
    nextProblemContribution.id = QString(SuEditorActionIds::NextProblem);
    nextProblemContribution.target = QString(QcwWindowActionIds::MenuEdit);
    nextProblemContribution.commandId = QString(SuEditorActionIds::NextProblem);
    nextProblemContribution.groupId = QStringLiteral("problems");
    contributionRegistry->registerContribution(nextProblemContribution);

    QcwCommandInfo previousProblemInfo;
    previousProblemInfo.id = QString(SuEditorActionIds::PreviousProblem);
    previousProblemInfo.category = QString(QcwWindowActionIds::MenuEdit);
    previousProblemInfo.label = SuWindow::tr("Previous &Problem");
    previousProblemInfo.description = SuWindow::tr("Move to the previous problem in the current file");
    previousProblemInfo.defaultShortcut = QKeySequence { QStringLiteral("Shift+F8") };
    registerCommandKeepingIcon(commandRegistry, previousProblemInfo);

    QcwContribution previousProblemContribution;
    previousProblemContribution.id = QString(SuEditorActionIds::PreviousProblem);
    previousProblemContribution.target = QString(QcwWindowActionIds::MenuEdit);
    previousProblemContribution.commandId = QString(SuEditorActionIds::PreviousProblem);
    previousProblemContribution.groupId = QStringLiteral("problems");
    previousProblemContribution.after = QString(SuEditorActionIds::NextProblem);
    contributionRegistry->registerContribution(previousProblemContribution);

    // The Vim switch is a global editor setting, not an editor-local command. A checkable
    // command keeps the Edit entry and the main-tool-bar button in step. The handler writes the
    // setting and republishes it, exactly like Preferences > Editor > Enable Vim mode.
    QcwCommandInfo vimInfo;
    vimInfo.id = QString(SuEditorActionIds::ToggleVimMode);
    vimInfo.category = QString(QcwWindowActionIds::MenuEdit);
    vimInfo.label = SuWindow::tr("Vim &Mode");
    vimInfo.description = SuWindow::tr("Toggle Vim modal editing for every editor");
    vimInfo.icon = SuIcons::icon(SuIconNames::Vim);
    vimInfo.checkable = true;
    registerCommandKeepingIcon(commandRegistry, vimInfo);

    QcwContribution vimContribution;
    vimContribution.id = QString(SuEditorActionIds::ToggleVimMode);
    vimContribution.target = QString(QcwWindowActionIds::MenuEdit);
    vimContribution.commandId = QString(SuEditorActionIds::ToggleVimMode);
    vimContribution.groupId = QStringLiteral("settings");
    vimContribution.after = QString(SuEditorActionIds::Format);
    contributionRegistry->registerContribution(vimContribution);

    if (!metadataOnly)
    {
        vimModeHandler = new QcwLambdaCommandHandler { owner };
        vimModeHandler->onChecked([]()
        {
            return SuEditorSettings::load().vim;
        });
        vimModeHandler->onSetChecked([](bool checked)
        {
            SuEditorSettings settings = SuEditorSettings::load();
            if (settings.vim == checked)
            {
                return;
            }
            settings.vim = checked;
            SuEditorSettings::save(settings);
            SuEditorSettings::publishChanged();
        });
        vimModeHandler->onExecute([](const QVariantMap&)
        {
        });
        owner->registerHandler(QString(SuEditorActionIds::ToggleVimMode), vimModeHandler);
    }

    // Word wrap and whitespace visibility are also editor settings. Their checkable commands
    // keep the Edit menu, the command palette and the main-tool-bar whitespace button in step
    // with Preferences > Editor > Display.
    QcwCommandInfo wordWrapInfo;
    wordWrapInfo.id = QString(SuEditorActionIds::ToggleWordWrap);
    wordWrapInfo.category = QString(QcwWindowActionIds::MenuEdit);
    wordWrapInfo.label = SuWindow::tr("Word &Wrap");
    wordWrapInfo.description = SuWindow::tr("Wrap long lines in editors, consoles and unified diffs");
    wordWrapInfo.icon = SuIcons::icon(SuIconNames::WordWrap);
    wordWrapInfo.checkable = true;
    registerCommandKeepingIcon(commandRegistry, wordWrapInfo);

    QcwContribution wordWrapContribution;
    wordWrapContribution.id = QString(SuEditorActionIds::ToggleWordWrap);
    wordWrapContribution.target = QString(QcwWindowActionIds::MenuEdit);
    wordWrapContribution.commandId = QString(SuEditorActionIds::ToggleWordWrap);
    wordWrapContribution.groupId = QStringLiteral("settings");
    wordWrapContribution.after = QString(SuEditorActionIds::ToggleVimMode);
    contributionRegistry->registerContribution(wordWrapContribution);

    QcwCommandInfo whitespaceInfo;
    whitespaceInfo.id = QString(SuEditorActionIds::ToggleWhitespace);
    whitespaceInfo.category = QString(QcwWindowActionIds::MenuEdit);
    whitespaceInfo.label = SuWindow::tr("Show W&hitespace");
    whitespaceInfo.description = SuWindow::tr("Show spaces and tabs as visible glyphs");
    whitespaceInfo.icon = SuIcons::icon(SuIconNames::Whitespace);
    whitespaceInfo.checkable = true;
    registerCommandKeepingIcon(commandRegistry, whitespaceInfo);

    QcwContribution whitespaceContribution;
    whitespaceContribution.id = QString(SuEditorActionIds::ToggleWhitespace);
    whitespaceContribution.target = QString(QcwWindowActionIds::MenuEdit);
    whitespaceContribution.commandId = QString(SuEditorActionIds::ToggleWhitespace);
    whitespaceContribution.groupId = QStringLiteral("settings");
    whitespaceContribution.after = QString(SuEditorActionIds::ToggleWordWrap);
    contributionRegistry->registerContribution(whitespaceContribution);

    if (!metadataOnly)
    {
        wordWrapHandler = new QcwLambdaCommandHandler { owner };
        wordWrapHandler->onChecked([]()
        {
            return SuEditorSettings::load().wordWrap;
        });
        wordWrapHandler->onSetChecked([](bool checked)
        {
            SuEditorSettings settings = SuEditorSettings::load();
            if (settings.wordWrap == checked)
            {
                return;
            }
            settings.wordWrap = checked;
            SuEditorSettings::save(settings);
            SuEditorSettings::publishChanged();
        });
        wordWrapHandler->onExecute([](const QVariantMap&)
        {
        });
        owner->registerHandler(QString(SuEditorActionIds::ToggleWordWrap), wordWrapHandler);

        whitespaceHandler = new QcwLambdaCommandHandler { owner };
        whitespaceHandler->onChecked([]()
        {
            return SuEditorSettings::load().showWhitespace;
        });
        whitespaceHandler->onSetChecked([](bool checked)
        {
            SuEditorSettings settings = SuEditorSettings::load();
            if (settings.showWhitespace == checked)
            {
                return;
            }
            settings.showWhitespace = checked;
            SuEditorSettings::save(settings);
            SuEditorSettings::publishChanged();
        });
        whitespaceHandler->onExecute([](const QVariantMap&)
        {
        });
        owner->registerHandler(QString(SuEditorActionIds::ToggleWhitespace), whitespaceHandler);
    }
}

void SuWindowPrivate::registerFindInFilesCommand()
{
    QcwCommandInfo info;
    info.id = QString(SuWindowActionIds::FindInFiles);
    info.category = QString(QcwWindowActionIds::MenuEdit);
    info.label = SuWindow::tr("Find in F&iles...");
    info.description = SuWindow::tr("Search the open projects for text");
    info.defaultShortcut = QKeySequence { QStringLiteral("Ctrl+Shift+F") };
    registerCommandKeepingIcon(commandRegistry, info);

    if (!metadataOnly)
    {
        QcwContribution contribution;
        contribution.id = QString(SuWindowActionIds::FindInFiles);
        contribution.target = QString(QcwWindowActionIds::MenuEdit);
        contribution.commandId = QString(SuWindowActionIds::FindInFiles);
        contribution.groupId = QStringLiteral("navigation");
        contribution.after = QString(SuEditorActionIds::FindReferences);
        contributionRegistry->registerContribution(contribution);

        auto* handler = new QcwLambdaCommandHandler { owner };
        handler->onExecute([this](const QVariantMap&)
        {
            if (auto* service = SuServices::get<SuFindInFilesService>())
            {
                service->showFindInFilesDialog(owner);
            }
        });
        handler->onEnabled([this]()
        {
            if (!SuServices::get<SuFindInFilesService>())
            {
                return false;
            }

            for (SuProject* project : projectManager->allProjects())
            {
                if (project && project->isOpened())
                {
                    return true;
                }
            }

            // "Files opened in editors" is a valid scope even when no project is open.
            if (auto* editors = SuServices::get<SuEditorService>())
            {
                for (SuEditor* editor : editors->openEditors())
                {
                    if (editor && !editor->filePath().isEmpty())
                    {
                        return true;
                    }
                }
            }
            return false;
        });

        findInFilesHandler = handler;
        owner->registerHandler(QString(SuWindowActionIds::FindInFiles), handler);

        const auto notify = [this]()
        {
            if (findInFilesHandler)
            {
                findInFilesHandler->notifyStateChanged();
            }
        };
        QObject::connect(projectManager, &SuProjectManager::projectAdded, owner, [notify](const QString&)
        {
            notify();
        });

        QObject::connect(projectManager, &SuProjectManager::projectRemoved, owner, [notify](const QString&)
        {
            notify();
        });
        QObject::connect(projectManager, &SuProjectManager::projectOpened, owner, [notify](const QString&)
        {
            notify();
        });
        QObject::connect(projectManager, &SuProjectManager::projectClosed, owner, [notify](const QString&)
        {
            notify();
        });
    }
}

void SuWindowPrivate::registerNewItemCommands()
{
    // The commands are listed here, but the Project view supplies their handlers: creating a
    // file needs the selected project directory, which only the view knows. The File > New
    // entries therefore enable themselves while the project tree is the current view.
    const auto registerCommand = [this](QLatin1String commandId, const QString& label, const QString& description)
    {
        QcwCommandInfo info;
        info.id = QString(commandId);
        info.category = QString(QcwWindowActionIds::MenuFile);
        info.label = label;
        info.description = description;
        registerCommandKeepingIcon(commandRegistry, info);
    };

    registerCommand(SuWindowActionIds::NewFileCommand, SuWindow::tr("&File..."),
                    SuWindow::tr("Create a file in the selected project directory"));
    registerCommand(SuWindowActionIds::NewFolderCommand, SuWindow::tr("&Folder..."),
                    SuWindow::tr("Create a folder in the selected project directory"));

    const auto registerContribution = [this](QLatin1String contributionId, QLatin1String commandId, QLatin1String after)
    {
        QcwContribution contribution;
        contribution.id = QString(contributionId);
        contribution.target = QString(SuWindowActionIds::NewMenu);
        contribution.commandId = QString(commandId);
        contribution.groupId = QStringLiteral("file-new");
        contribution.after = QString(after);
        contributionRegistry->registerContribution(contribution);
    };

    registerContribution(SuWindowActionIds::NewFileContribution, SuWindowActionIds::NewFileCommand,
                         SuWindowActionIds::NewProjectContribution);
    registerContribution(SuWindowActionIds::NewFolderContribution, SuWindowActionIds::NewFolderCommand,
                         SuWindowActionIds::NewFileContribution);
}

void SuWindowPrivate::showNewProjectDialog()
{
    // Which creators exist is a deployment decision: the application's plugin set is the IDE.
    // A user who deliberately loads another IDE's project plugins may create those projects
    // here too.
    SuProjectCreatingDialog dialog { owner };
    dialog.exec();
}

void SuWindowPrivate::showOpenFileDialog()
{
    auto* service = SuServices::get<SuEditorService>();
    if (!service)
    {
        return;
    }

    QSettings settings = QcwSettings::get();
    QString directory = settings.value(QLatin1String { LastOpenDirectoryKey }).toString();
    if (directory.isEmpty() || !QFileInfo { directory }.isDir())
    {
        directory = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    }
    if (directory.isEmpty())
    {
        directory = QDir::homePath();
    }

    const QString path =
        QFileDialog::getOpenFileName(owner, SuWindow::tr("Open File"), directory, SuWindow::tr("All Files (*)"));
    if (path.isEmpty())
    {
        return;
    }

    settings.setValue(QLatin1String { LastOpenDirectoryKey }, QFileInfo { path }.absolutePath());
    settings.sync();

    if (!service->openFile(owner, path))
    {
        QMessageBox::warning(owner, SuWindow::tr("Open File"),
                             SuWindow::tr("The file could not be opened: %1").arg(path));
    }
}

void SuWindowPrivate::showCompareFilesDialog()
{
    auto* service = SuServices::get<SuDiffService>();
    if (!service)
    {
        return;
    }

    QStringList files;
    if (auto* projectView = qobject_cast<SuProjectView*>(owner->currentView()))
    {
        for (const QString& path : projectView->selectedPaths())
        {
            if (QFileInfo { path }.isFile())
            {
                files.append(path);
            }
        }
    }

    QSettings settings = QcwSettings::get();
    QString directory = settings.value(QLatin1String { LastOpenDirectoryKey }).toString();
    if (directory.isEmpty() || !QFileInfo { directory }.isDir())
    {
        directory = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    }
    if (directory.isEmpty())
    {
        directory = QDir::homePath();
    }

    if (files.size() != 2)
    {
        files = QFileDialog::getOpenFileNames(owner, SuWindow::tr("Compare Files"), directory,
                                              SuWindow::tr("All Files (*)"));
        if (files.isEmpty())
        {
            return;
        }
        if (files.size() == 1)
        {
            const QString second =
                QFileDialog::getOpenFileName(owner, SuWindow::tr("Compare Files - Second File"),
                                             QFileInfo { files.first() }.absolutePath(), SuWindow::tr("All Files (*)"));
            if (second.isEmpty())
            {
                return;
            }
            files.append(second);
        }
        if (files.size() != 2)
        {
            QMessageBox::information(owner, SuWindow::tr("Compare Files"),
                                     SuWindow::tr("Select exactly two files to compare."));
            return;
        }
    }

    settings.setValue(QLatin1String { LastOpenDirectoryKey }, QFileInfo { files.first() }.absolutePath());
    settings.sync();

    const auto sideFor = [](const QString& path)
    {
        SuDiffSide side;
        side.path = path;
        side.label = QFileInfo { path }.fileName();
        if (auto* editors = SuServices::get<SuEditorService>())
        {
            if (auto* editor = editors->editorForFile(path))
            {
                // The open buffer is the authoritative text for a modified tab.
                side.text = editor->text();
            }
        }
        return side;
    };

    const SuDiffSide left = sideFor(files.at(0));
    const SuDiffSide right = sideFor(files.at(1));
    service->showDiff(owner, left, right,
                      SuWindow::tr("Compare %1 and %2")
                          .arg(QFileInfo { files.at(0) }.fileName(), QFileInfo { files.at(1) }.fileName()));
}

void SuWindowPrivate::openRecentFile(const QString& path)
{
    auto* service = SuServices::get<SuEditorService>();
    if (!service)
    {
        return;
    }

    if (!QFileInfo { path }.isFile())
    {
        forgetRecentFile(path);
        populateRecentMenu();
        QMessageBox::warning(owner, SuWindow::tr("Open Recent File"),
                             SuWindow::tr("The file no longer exists: %1").arg(path));
        return;
    }

    if (!service->openFile(owner, path))
    {
        QMessageBox::warning(owner, SuWindow::tr("Open Recent File"),
                             SuWindow::tr("The file could not be opened: %1").arg(path));
    }
}

void SuWindowPrivate::rememberRecentFile(const QString& path)
{
    addRecentFileToList(path);
}

void SuWindowPrivate::populateRecentMenu()
{
    if (!recentMenu || !clearRecentAction)
    {
        return;
    }

    recentMenu->clear();

    const QStringList files = loadRecentFiles();
    for (const QString& path : files)
    {
        QString label = QDir::toNativeSeparators(path);
        // A path may contain '&', which QAction would otherwise interpret as a mnemonic.
        label.replace(QLatin1Char('&'), QStringLiteral("&&"));
        QAction* action = recentMenu->addAction(label);
        action->setData(path);
        action->setToolTip(path);
        action->setStatusTip(path);
        QObject::connect(action, &QAction::triggered, owner, [this, path]()
        {
            openRecentFile(path);
        });
    }

    if (files.isEmpty())
    {
        QAction* empty = recentMenu->addAction(SuWindow::tr("No Recent Files"));
        empty->setEnabled(false);
    }

    recentMenu->addSeparator();
    clearRecentAction->setEnabled(!files.isEmpty());
    recentMenu->addAction(clearRecentAction);
}

void SuWindowPrivate::ensureFileMenu()
{
    ensureNewMenu();

    auto* fileMenu = owner->menu(QcwWindowActionIds::MenuFile);
    if (!fileMenu || !recentMenu)
    {
        return;
    }

    QAction* openAction = owner->commandAction(QString(SuWindowActionIds::OpenFileCommand));
    const QList<QAction*> actions = fileMenu->actions();
    if (openAction && !actions.contains(openAction))
    {
        fileMenu->insertAction(actions.isEmpty() ? nullptr : actions.constFirst(), openAction);
    }

    if (!fileMenu->actions().contains(recentMenu->menuAction()))
    {
        const int openIndex = openAction ? fileMenu->actions().indexOf(openAction) : -1;
        if (openIndex >= 0)
        {
            fileMenu->insertMenu(fileMenu->actions().value(openIndex + 1), recentMenu);
        }
        else
        {
            fileMenu->addMenu(recentMenu);
        }
    }

    populateRecentMenu();
}

void SuWindowPrivate::ensureNewMenu()
{
    auto* fileMenu = owner->menu(QcwWindowActionIds::MenuFile);
    if (!fileMenu || !newMenu)
    {
        return;
    }

    if (fileMenu->actions().contains(newMenu->menuAction()))
    {
        return;
    }

    const auto actions = fileMenu->actions();
    if (actions.isEmpty())
    {
        fileMenu->addMenu(newMenu);
        return;
    }

    fileMenu->insertMenu(actions.constFirst(), newMenu);
}

SuWindowPrivate::SuWindowPrivate(SuWindow* interface) :
    owner { interface }
{
}

void SuWindowPrivate::setupNavigateMenu()
{
    navigateMenu = new QMenu { SuWindow::tr("&Navigate"), owner };
    // Navigate sits between Run and Vcs; every other top-level menu is created by now.
    owner->menuBar()->insertMenu(vcsMenu->menuAction(), navigateMenu);
    owner->registeredMenus().insert(QString(SuNavigateActionIds::NavigateMenu), navigateMenu);

    recentVisitedMenu = new QMenu { SuWindow::tr("Recently &Visited"), owner };
    recentEditsMenu = new QMenu { SuWindow::tr("Recent &Edits"), owner };

    // The two lists always belong at the end of the menu, whatever the contributions added, so
    // they are re-appended right before the menu opens instead of at registration time.
    QObject::connect(navigateMenu, &QMenu::aboutToShow, owner, [this]()
    {
        refreshNavigateListMenus();
    });
    QObject::connect(recentVisitedMenu, &QMenu::aboutToShow, owner, [this]()
    {
        owner->fillNavigateList(recentVisitedMenu,
                                navigationHistory ? navigationHistory->visitedEntries() : QList<SuNavigationEntry> {});
    });
    QObject::connect(recentEditsMenu, &QMenu::aboutToShow, owner, [this]()
    {
        owner->fillNavigateList(recentEditsMenu,
                                navigationHistory ? navigationHistory->editEntries() : QList<SuNavigationEntry> {});
    });

    registerNavigateCommands();
}

void SuWindowPrivate::registerNavigateCommands()
{
    const auto registerCommand = [this](QLatin1String commandId, const QString& label, const QString& description,
                                        const QKeySequence& shortcut, QLatin1String iconName = {})
    {
        QcwCommandInfo info;
        info.id = QString(commandId);
        info.category = QString(SuNavigateActionIds::NavigateMenu);
        info.label = label;
        info.description = description;
        info.defaultShortcut = shortcut;
        if (!iconName.isEmpty())
        {
            info.icon = SuIcons::icon(iconName);
        }
        registerCommandKeepingIcon(commandRegistry, info);
    };

    registerCommand(SuNavigateActionIds::GoToLine, SuWindow::tr("Go to &Line..."),
                    SuWindow::tr("Jump to a line in the current file"), QKeySequence { QStringLiteral("Ctrl+L") });
    // Navigation history and edit history are different chains, so they get different glyphs:
    // the full arrows move between navigation locations, the chevrons step through edit locations.
    registerCommand(SuNavigateActionIds::Back, SuWindow::tr("&Back"),
                    SuWindow::tr("Go back to the previous navigation location"),
                    QKeySequence { Qt::ALT | Qt::Key_Left }, SuIconNames::ArrowLeft);
    registerCommand(SuNavigateActionIds::Forward, SuWindow::tr("&Forward"),
                    SuWindow::tr("Go forward to the next navigation location"),
                    QKeySequence { Qt::ALT | Qt::Key_Right }, SuIconNames::ArrowRight);
    registerCommand(SuNavigateActionIds::PreviousEdit, SuWindow::tr("Previous &Edit Location"),
                    SuWindow::tr("Jump to the previous place that was edited"),
                    QKeySequence { Qt::CTRL | Qt::ALT | Qt::Key_Left }, SuIconNames::ChevronLeft);
    registerCommand(SuNavigateActionIds::NextEdit, SuWindow::tr("&Next Edit Location"),
                    SuWindow::tr("Jump to the next place that was edited"),
                    QKeySequence { Qt::CTRL | Qt::ALT | Qt::Key_Right }, SuIconNames::ChevronRight);

    const auto registerContribution = [this](QLatin1String contributionId, QLatin1String commandId, QLatin1String after)
    {
        QcwContribution contribution;
        contribution.id = QString(contributionId);
        contribution.target = QString(SuNavigateActionIds::NavigateMenu);
        contribution.commandId = QString(commandId);
        contribution.groupId = QStringLiteral("navigate");
        contribution.after = QString(after);
        contributionRegistry->registerContribution(contribution);
    };

    // Go to Definition already exists in the Edit menu; a second contribution adds the same
    // command here without duplicating the command itself.
    registerContribution(SuNavigateActionIds::DefinitionContribution, SuEditorActionIds::GoToDefinition, {});
    registerContribution(QLatin1String { "gusu/Navigate/goToLine" }, SuNavigateActionIds::GoToLine,
                         SuNavigateActionIds::DefinitionContribution);
    registerContribution(QLatin1String { "gusu/Navigate/back" }, SuNavigateActionIds::Back,
                         QLatin1String { "gusu/Navigate/goToLine" });
    registerContribution(QLatin1String { "gusu/Navigate/forward" }, SuNavigateActionIds::Forward,
                         QLatin1String { "gusu/Navigate/back" });
    registerContribution(QLatin1String { "gusu/Navigate/previousEdit" }, SuNavigateActionIds::PreviousEdit,
                         QLatin1String { "gusu/Navigate/forward" });
    registerContribution(QLatin1String { "gusu/Navigate/nextEdit" }, SuNavigateActionIds::NextEdit,
                         QLatin1String { "gusu/Navigate/previousEdit" });

    const auto addHistoryHandler = [this](QLatin1String commandId,
                                          const std::function<SuNavigationEntry(SuNavigationHistory&)>& step,
                                          const std::function<bool(const SuNavigationHistory&)>& available,
                                          QcwLambdaCommandHandler** slot, bool updateCurrent)
    {
        if (metadataOnly)
        {
            return;
        }
        auto* handler = new QcwLambdaCommandHandler { owner };
        handler->onExecute([this, step, updateCurrent](const QVariantMap&)
        {
            if (!navigationHistory)
            {
                return;
            }

            // Back/Forward save the caret the user is leaving into the active entry before the
            // cursor moves; otherwise Forward would return to the old recorded position.
            if (updateCurrent)
            {
                if (auto* editor = qobject_cast<SuEditor*>(owner->currentView()))
                {
                    const SuNavigationEntry entry = entryForEditor(editor);
                    if (entry.isValid())
                    {
                        navigationHistory->updateCurrentNavigation(entry);
                    }
                }
            }

            jumpToNavigationEntry(step(*navigationHistory));
        });
        handler->onEnabled([this, available]()
        {
            return navigationHistory && available(*navigationHistory);
        });
        owner->registerHandler(QString(commandId), handler);
        *slot = handler;
    };

    addHistoryHandler(SuNavigateActionIds::Back,
                      [](SuNavigationHistory& history)
    {
        return history.goBack();
    }, [](const SuNavigationHistory& history)
    {
        return history.canGoBack();
    }, &backHandler, true);
    addHistoryHandler(SuNavigateActionIds::Forward,
                      [](SuNavigationHistory& history)
    {
        return history.goForward();
    }, [](const SuNavigationHistory& history)
    {
        return history.canGoForward();
    }, &forwardHandler, true);
    addHistoryHandler(SuNavigateActionIds::PreviousEdit,
                      [](SuNavigationHistory& history)
    {
        return history.goToPreviousEdit();
    }, [](const SuNavigationHistory& history)
    {
        return history.canGoToPreviousEdit();
    }, &previousEditHandler, false);
    addHistoryHandler(SuNavigateActionIds::NextEdit,
                      [](SuNavigationHistory& history)
    {
        return history.goToNextEdit();
    }, [](const SuNavigationHistory& history)
    {
        return history.canGoToNextEdit();
    }, &nextEditHandler, false);
}

void SuWindowPrivate::connectNavigationHistory()
{
    if (navigationWired)
    {
        return;
    }
    navigationWired = true;

    if (!navigationHistory)
    {
        navigationHistory = new SuNavigationHistory { owner };
        QObject::connect(navigationHistory, &SuNavigationHistory::changed, owner, [this]()
        {
            for (auto* handler : { backHandler, forwardHandler, previousEditHandler, nextEditHandler })
            {
                if (handler)
                {
                    handler->notifyStateChanged();
                }
            }
        });
    }

    // The editor reports a navigation's takeoff and arrival as window topics; the window owns
    // the history, exactly like the reference IDE's workbench NavigationHistory owning the locations its
    // editors create. A plain cursor move publishes only SelectionTopic, which ends an edit
    // traversal but does not add a navigation entry.
    if (auto* topics = QcwTopicService::forApplication())
    {
        topics->subscribe(QString(SuEditorSettings::ChangedTopic), owner, [this](const QVariantMap&)
        {
            for (auto* handler : { vimModeHandler, wordWrapHandler, whitespaceHandler })
            {
                if (handler)
                {
                    handler->notifyStateChanged();
                }
            }
        });
    }

    if (auto* topics = owner->topicService())
    {
        topics->subscribe(QString(SuSelectionKeys::NavigationStartTopic), owner, [this](const QVariantMap& payload)
        {
            if (!replayingNavigation)
            {
                recordNavigationFromPayload(payload, false);
            }
        });
        topics->subscribe(QString(SuSelectionKeys::NavigationTopic), owner, [this](const QVariantMap& payload)
        {
            if (!replayingNavigation)
            {
                recordNavigationFromPayload(payload, true);
            }
        });
        topics->subscribe(QString(SuSelectionKeys::SelectionTopic), owner, [this](const QVariantMap&)
        {
            if (!replayingNavigation && navigationHistory)
            {
                navigationHistory->resetEditTraversal();
            }
        });
    }

    QObject::connect(owner, &QcwWindow::currentViewChanged, owner, [this]()
    {
        handleCurrentViewChangeForNavigation();
    });

    navigationEditor = qobject_cast<SuEditor*>(owner->currentView());
    recordNavigationForEditor(navigationEditor);
    trackCurrentEditor();
}

void SuWindowPrivate::disconnectTopics()
{
    if (auto* topics = QcwTopicService::forApplication())
    {
        topics->unsubscribe(QString(SuEditorSettings::ChangedTopic), owner);
    }
    if (auto* topics = owner->topicService())
    {
        topics->unsubscribe(QString(SuSelectionKeys::NavigationStartTopic), owner);
        topics->unsubscribe(QString(SuSelectionKeys::NavigationTopic), owner);
        topics->unsubscribe(QString(SuSelectionKeys::SelectionTopic), owner);
    }
}

void SuWindowPrivate::trackCurrentEditor()
{
    QObject::disconnect(editConnection);
    editConnection = {};

    if (auto* editor = qobject_cast<SuEditor*>(owner->currentView()))
    {
        editConnection = QObject::connect(editor, &SuEditor::textChanged, owner, [this, editor]()
        {
            editSource = editor;
            if (editTimer)
            {
                editTimer->start();
            }
        });
    }
}

void SuWindowPrivate::handleCurrentViewChangeForNavigation()
{
    // A debounced edit still belongs to the editor being left, so flush it before the new
    // current view replaces the pending source.
    if (editTimer && editTimer->isActive())
    {
        editTimer->stop();
        recordCurrentEditorEdit();
    }

    auto* editor = qobject_cast<SuEditor*>(owner->currentView());

    if (replayingNavigation)
    {
        // Back/Forward/Previous/Next just activated the target editor. The history already
        // points at that location; record nothing and remember the new editor for the next
        // takeoff update.
        navigationEditor = editor;
        trackCurrentEditor();
        return;
    }

    // The caret may have moved since the active entry was recorded. The reference IDE updates the current
    // location before adding the next one, so Forward returns to where the user actually left.
    if (navigationEditor && navigationHistory)
    {
        const SuNavigationEntry leaving = entryForEditor(navigationEditor);
        if (leaving.isValid())
        {
            navigationHistory->updateCurrentNavigation(leaving);
        }
    }

    navigationEditor = editor;
    if (editor && navigationHistory)
    {
        const SuNavigationEntry entry = entryForEditor(editor);
        if (entry.isValid())
        {
            navigationHistory->recordNavigation(entry);
            navigationActivationPending = true;
            QTimer::singleShot(0, owner, [this]()
            {
                navigationActivationPending = false;
            });
        }
    }
    trackCurrentEditor();
}

void SuWindowPrivate::recordNavigationForEditor(SuEditor* editor)
{
    if (!navigationHistory)
    {
        return;
    }

    const SuNavigationEntry entry = entryForEditor(editor);
    if (entry.isValid())
    {
        navigationHistory->recordNavigation(entry);
    }
}

void SuWindowPrivate::recordNavigationFromPayload(const QVariantMap& payload, bool arrival)
{
    if (!navigationHistory)
    {
        return;
    }

    const QString path = payload.value(QString(SuSelectionKeys::Path)).toString();
    const int line = payload.value(QString(SuSelectionKeys::Line)).toInt();
    const int column = payload.value(QString(SuSelectionKeys::Column)).toInt();
    if (path.isEmpty() || line <= 0)
    {
        return;
    }

    // Only the current editor's own navigation may enter the history; a late topic from a tab
    // that lost the race must not move Back to a hidden file.
    auto* editor = qobject_cast<SuEditor*>(owner->currentView());
    if (!editor || QDir::cleanPath(editor->filePath()) != QDir::cleanPath(path))
    {
        return;
    }

    SuNavigationEntry entry;
    entry.path = path;
    entry.line = line;
    entry.column = qMax(1, column);
    entry.offset = editor->currentOffset();

    if (arrival)
    {
        // The editor was activated and navigated in the same event-loop turn: the activation
        // location (usually line 1) is not a meaningful history stop, so the arrival replaces
        // it. This is what makes Back from an Open Declaration return to the source file
        // instead of stopping on the target's initial line.
        if (navigationActivationPending && navigationHistory->currentEntry().path == entry.path)
        {
            navigationHistory->updateCurrentNavigation(entry);
            navigationActivationPending = false;
            return;
        }
        navigationHistory->recordNavigation(entry);
        return;
    }

    // The reference IDE's selectAndReveal() does not mark a takeoff at document offset 0. Keep the
    // provisional activation in that case so the arrival can replace it; any later takeoff is a
    // real stop, so the arrival appends after it.
    if (entry.line > 1 || entry.column > 1)
    {
        navigationActivationPending = false;
    }
    navigationHistory->recordNavigation(entry);
}

SuNavigationEntry SuWindowPrivate::entryForEditor(SuEditor* editor) const
{
    SuNavigationEntry entry;
    if (!editor)
    {
        return entry;
    }

    const QString path = editor->filePath();
    // A historical snapshot lives under a pseudo path that does not exist on disk and cannot be
    // reopened; it must not enter the history the Back command replays.
    if (path.isEmpty() || !QFileInfo::exists(path))
    {
        return entry;
    }

    entry.path = path;
    entry.line = qMax(1, editor->currentBlock() + 1);
    entry.column = qMax(1, editor->currentColumn() + 1);
    entry.offset = editor->currentOffset();
    return entry;
}

void SuWindowPrivate::recordCurrentEditorEdit()
{
    if (!navigationHistory || editSource.isNull())
    {
        return;
    }

    // Read the position from the editor that produced the change, not from whatever is current
    // now: the tab may have switched while the timer was running.
    const SuNavigationEntry entry = entryForEditor(editSource.data());
    if (entry.isValid())
    {
        navigationHistory->recordEdit(entry);
    }
}

void SuWindowPrivate::jumpToNavigationEntry(const SuNavigationEntry& entry)
{
    if (!entry.isValid())
    {
        return;
    }

    auto* service = SuServices::get<SuEditorService>();
    if (!service)
    {
        return;
    }

    // Back/Forward restore the recorded caret even when the file is already open; that is the
    // The reference IDE's behavior and the reason a file may appear several times in the history. The replay
    // opens/activates the editor and publishes the topics, which must not rewrite the history.
    const bool wasReplaying = replayingNavigation;
    replayingNavigation = true;
    service->openFileAt(owner, entry.path, entry.line, entry.column, true);
    replayingNavigation = wasReplaying;
}

void SuWindowPrivate::refreshNavigateListMenus()
{
    for (QMenu* menu : { recentVisitedMenu, recentEditsMenu })
    {
        if (menu && navigateMenu->actions().contains(menu->menuAction()))
        {
            navigateMenu->removeAction(menu->menuAction());
        }
    }

    if (!navigateMenu->actions().isEmpty())
    {
        navigateMenu->addSeparator();
    }
    navigateMenu->addMenu(recentVisitedMenu);
    navigateMenu->addMenu(recentEditsMenu);
}

void SuWindow::fillNavigateList(QMenu* menu, const QList<SuNavigationEntry>& entries)
{
    menu->clear();
    if (entries.isEmpty())
    {
        QAction* empty = menu->addAction(tr("(empty)"));
        empty->setEnabled(false);
        return;
    }

    constexpr int MaxEntries = 20;
    int shown = 0;
    for (const SuNavigationEntry& entry : entries)
    {
        if (++shown > MaxEntries)
        {
            break;
        }

        // Both lists are locations, not files: two navigation entries in one file are distinct,
        // so the line is part of the label.
        const QString displayPath = QDir::toNativeSeparators(projectManager->displayPathFor(entry.path));
        const QString label = QStringLiteral("%1:%2").arg(displayPath).arg(entry.line);
        QAction* action = menu->addAction(label);
        action->setToolTip(QDir::toNativeSeparators(entry.path));
        QObject::connect(action, &QAction::triggered, this, [this, entry]()
        {
            impl->jumpToNavigationEntry(entry);
        });
    }
}

void SuWindow::fillHistoryMenu(QMenu* menu, const QList<SuNavigationEntry>& entries, bool forward)
{
    menu->clear();
    if (entries.isEmpty())
    {
        QAction* empty = menu->addAction(tr("(empty)"));
        empty->setEnabled(false);
        return;
    }

    // The reference IDE's NavigationHistoryAction collapses adjacent entries that share the same editor
    // into one item labelled "<title> (N locations)". The item jumps to the nearest entry of
    // the run, which is what shiftCurrentEntry() does for the retained first entry.
    constexpr int MaxEntries = 10;
    int shown = 0;
    for (int index = 0; index < entries.size() && shown < MaxEntries;)
    {
        const QString path = entries.at(index).path;
        int count = 1;
        while (index + count < entries.size() && entries.at(index + count).path == path)
        {
            ++count;
        }

        const int steps = index + 1;
        const QString displayPath = QDir::toNativeSeparators(projectManager->displayPathFor(path));
        const QString label = count > 1 ? SuWindow::tr("%1 (%2 locations)").arg(displayPath).arg(count) : displayPath;
        QAction* action = menu->addAction(label);
        action->setToolTip(QDir::toNativeSeparators(path));
        QObject::connect(action, &QAction::triggered, this, [this, forward, steps]()
        {
            if (!impl->navigationHistory)
            {
                return;
            }

            if (auto* editor = qobject_cast<SuEditor*>(currentView()))
            {
                const SuNavigationEntry current = impl->entryForEditor(editor);
                if (current.isValid())
                {
                    impl->navigationHistory->updateCurrentNavigation(current);
                }
            }

            impl->jumpToNavigationEntry(forward ? impl->navigationHistory->goForward(steps) :
                                                  impl->navigationHistory->goBack(steps));
        });

        ++shown;
        index += count;
    }
}

void SuWindowPrivate::setupVcsMenu()
{
    vcsMenu = new QMenu { SuWindow::tr("&Vcs"), owner };

    auto* windowMenu = owner->menu(QcwWindowActionIds::MenuWindow);
    if (windowMenu)
    {
        owner->menuBar()->insertMenu(windowMenu->menuAction(), vcsMenu);
    }
    else
    {
        owner->menuBar()->addMenu(vcsMenu);
    }

    owner->registeredMenus().insert(QString(SuVcsActionIds::VcsMenu), vcsMenu);
    registerVcsCommands();
}

void SuWindowPrivate::registerVcsCommands()
{
    QcwCommandInfo info;
    info.id = QString(SuVcsActionIds::ShowChanges);
    info.category = QStringLiteral("Vcs");
    info.label = SuWindow::tr("&Show Changes");
    registerCommandKeepingIcon(commandRegistry, info);

    if (!metadataOnly)
    {
        showChangesHandler = new QcwLambdaCommandHandler { owner };
        showChangesHandler->onExecute([this](const QVariantMap&)
        {
            showChanges();
        });
        owner->registerHandler(QString(SuVcsActionIds::ShowChanges), showChangesHandler);

        QcwContribution contribution;
        contribution.id = QString(SuVcsActionIds::ShowChanges);
        contribution.target = QString(SuVcsActionIds::VcsMenu);
        contribution.commandId = QString(SuVcsActionIds::ShowChanges);
        contribution.groupId = QStringLiteral("view");
        contributionRegistry->registerContribution(contribution);

        vcsMenu->addSeparator();
    }
    const auto registerFileCommand = [this](QLatin1String id, const QString& label, VcsCommand command)
    {
        QcwCommandInfo fileInfo;
        fileInfo.id = QString(id);
        fileInfo.category = QStringLiteral("Vcs");
        fileInfo.label = label;
        registerCommandKeepingIcon(commandRegistry, fileInfo);

        if (metadataOnly)
        {
            return;
        }

        auto* handler = new QcwLambdaCommandHandler { owner };
        handler->onEnabled([this, command]()
        {
            return canVcsCommand(command);
        });
        handler->onExecute([this, command](const QVariantMap&)
        {
            runVcsCommand(command);
        });
        owner->registerHandler(QString(id), handler);
        vcsFileHandlers.append(handler);

        QcwContribution fileContribution;
        fileContribution.id = QString(id);
        fileContribution.target = QString(SuVcsActionIds::VcsMenu);
        fileContribution.commandId = QString(id);
        fileContribution.groupId = QStringLiteral("file");
        contributionRegistry->registerContribution(fileContribution);
    };
    registerFileCommand(SuVcsActionIds::DiffFile, SuWindow::tr("&Diff File"), VcsCommand::Diff);
    registerFileCommand(SuVcsActionIds::LogFile, SuWindow::tr("&Log File"), VcsCommand::Log);
    registerFileCommand(SuVcsActionIds::AnnotateFile, SuWindow::tr("A&nnotate File"), VcsCommand::Annotate);
    registerFileCommand(SuVcsActionIds::StageFile, SuWindow::tr("&Stage File"), VcsCommand::Stage);
    registerFileCommand(SuVcsActionIds::UnstageFile, SuWindow::tr("&Unstage File"), VcsCommand::Unstage);
    registerFileCommand(SuVcsActionIds::RevertFile, SuWindow::tr("&Revert File..."), VcsCommand::Revert);

    registerRepositoryCommands();
}


void SuWindowPrivate::registerRepositoryCommands()
{
    const auto add = [this](QLatin1String id, RepositoryCommand command, const QString& label, QLatin1String icon,
                            const QString& group)
    {
        QcwCommandInfo info;
        info.id = QString(id);
        info.category = QStringLiteral("Vcs");
        info.label = label;
        registerCommandKeepingIcon(commandRegistry, info);

        if (metadataOnly)
        {
            return;
        }

        auto* handler = new QcwLambdaCommandHandler { owner };
        handler->onEnabled([this, command]()
        {
            return canRepositoryCommand(command);
        });
        handler->onExecute([this, command](const QVariantMap&)
        {
            runRepositoryCommand(command);
        });
        owner->registerHandler(QString(id), handler);
        vcsRepositoryHandlers.append(handler);

        QcwContribution contribution;
        contribution.id = QString(id);
        contribution.target = QString(SuVcsActionIds::VcsMenu);
        contribution.commandId = QString(id);
        contribution.groupId = group;
        contributionRegistry->registerContribution(contribution);
    };

    add(SuVcsActionIds::Fetch, RepositoryCommand::Fetch, SuWindow::tr("&Fetch"), SuIconNames::GitFetch,
        QStringLiteral("remote"));
    add(SuVcsActionIds::Pull, RepositoryCommand::Pull, SuWindow::tr("Pu&ll"), SuIconNames::RepoPull,
        QStringLiteral("remote"));
    add(SuVcsActionIds::Push, RepositoryCommand::Push, SuWindow::tr("Pus&h"), SuIconNames::RepoPush,
        QStringLiteral("remote"));

    add(SuVcsActionIds::MergeBranch, RepositoryCommand::MergeBranch, SuWindow::tr("&Merge Branch..."),
        SuIconNames::GitMerge, QStringLiteral("integrate"));
    add(SuVcsActionIds::RebaseOnto, RepositoryCommand::RebaseOnto, SuWindow::tr("&Rebase onto Branch..."),
        SuIconNames::GitBranch, QStringLiteral("integrate"));
    add(SuVcsActionIds::ContinueRebase, RepositoryCommand::ContinueRebase, SuWindow::tr("&Continue Rebase"),
        SuIconNames::DebugContinue, QStringLiteral("integrate"));
    add(SuVcsActionIds::SkipRebase, RepositoryCommand::SkipRebase, SuWindow::tr("S&kip Rebase"), SuIconNames::StepOver,
        QStringLiteral("integrate"));
    add(SuVcsActionIds::AbortRebase, RepositoryCommand::AbortRebase, SuWindow::tr("A&bort Rebase"), SuIconNames::Clear,
        QStringLiteral("integrate"));
    add(SuVcsActionIds::AbortMerge, RepositoryCommand::AbortMerge, SuWindow::tr("A&bort Merge"), SuIconNames::Clear,
        QStringLiteral("integrate"));

    add(SuVcsActionIds::ManageStashes, RepositoryCommand::ManageStashes, SuWindow::tr("&Stashes..."),
        SuIconNames::GitStash, QStringLiteral("stash"));
    add(SuVcsActionIds::StashPop, RepositoryCommand::StashPop, SuWindow::tr("Stash &Pop"), SuIconNames::GitStashPop,
        QStringLiteral("stash"));

    add(SuVcsActionIds::RepositoryHistory, RepositoryCommand::RepositoryHistory, SuWindow::tr("Repository &History"),
        SuIconNames::History, QStringLiteral("history"));
    add(SuVcsActionIds::SwitchBranch, RepositoryCommand::SwitchBranch, SuWindow::tr("Switch &Branch..."),
        SuIconNames::GitBranch, QStringLiteral("branch"));
    add(SuVcsActionIds::NewBranch, RepositoryCommand::NewBranch, SuWindow::tr("&New Branch..."), SuIconNames::GitBranch,
        QStringLiteral("branch"));
    add(SuVcsActionIds::AmendCommit, RepositoryCommand::AmendCommit, SuWindow::tr("A&mend Last Commit..."),
        SuIconNames::GitCommit, QStringLiteral("commit"));
    add(SuVcsActionIds::ContinueOperation, RepositoryCommand::ContinueOperation, SuWindow::tr("&Continue Operation"),
        SuIconNames::DebugContinue, QStringLiteral("integrate"));
    add(SuVcsActionIds::AbortOperation, RepositoryCommand::AbortOperation, SuWindow::tr("Ab&ort Operation"),
        SuIconNames::Clear, QStringLiteral("integrate"));
    add(SuVcsActionIds::ManageTags, RepositoryCommand::ManageTags, SuWindow::tr("Ta&gs..."), SuIconNames::Tag,
        QStringLiteral("stash"));

    if (!metadataOnly)
    {
        setupVcsPullModeMenu();
    }
}

QString SuWindowPrivate::pullModeLabel(SuVcsPullMode mode)
{
    switch (mode)
    {
    case SuVcsPullMode::Merge:
        return SuWindow::tr("Merge");
    case SuVcsPullMode::Rebase:
        return SuWindow::tr("Rebase");
    case SuVcsPullMode::FastForwardOnly:
        break;
    }
    return SuWindow::tr("Fast-Forward Only");
}

void SuWindowPrivate::relabelPullModeMenu(QMenu* menu)
{
    if (!menu)
    {
        return;
    }

    menu->setTitle(SuWindow::tr("Pull &Mode"));
    for (QAction* action : menu->actions())
    {
        const QString name = action->objectName();
        if (name.endsWith(QStringLiteral("FastForward")))
        {
            action->setText(SuWindow::tr("&Fast-Forward Only"));
        }
        else if (name.endsWith(QStringLiteral("Default")))
        {
            action->setText(SuWindow::tr("Use &Workspace Default"));
        }
        else if (name.endsWith(QStringLiteral("Merge")))
        {
            action->setText(SuWindow::tr("&Merge"));
        }
        else if (name.endsWith(QStringLiteral("Rebase")))
        {
            action->setText(SuWindow::tr("&Rebase"));
        }
    }
}

QMenu* SuWindowPrivate::createPullModeMenu(const QString& objectPrefix,
                                           QWidget* parent,
                                           const std::function<QString()>& contextPath)
{
    auto* menu = new QMenu { SuWindow::tr("Pull &Mode"), parent };
    menu->setObjectName(objectPrefix + QStringLiteral("Menu"));

    auto* group = new QActionGroup { menu };
    group->setExclusive(true);

    // data() carries the mode, or -1 for the entry that means "no project override". The same
    // entry shape is used by the Vcs menu and by the project context menu, so both read the
    // stored value through the service instead of caching it.
    const auto addEntry = [&](const QString& label, const QString& objectName, int data)
    {
        auto* action = new QAction { label, menu };
        action->setObjectName(objectName);
        action->setCheckable(true);
        action->setData(data);
        group->addAction(action);
        menu->addAction(action);
        QObject::connect(action, &QAction::triggered, owner, [this, menu, contextPath, data]()
        {
            const bool useWorkspaceDefault = data < 0;
            applyVcsPullMode(contextPath(),
                             useWorkspaceDefault ? SuVcsPullMode::FastForwardOnly : static_cast<SuVcsPullMode>(data),
                             useWorkspaceDefault);
            refreshPullModeMenu(menu, contextPath());
        });
        return action;
    };

    addEntry(SuWindow::tr("&Fast-Forward Only"), objectPrefix + QStringLiteral("FastForward"),
             static_cast<int>(SuVcsPullMode::FastForwardOnly));
    addEntry(SuWindow::tr("&Merge"), objectPrefix + QStringLiteral("Merge"), static_cast<int>(SuVcsPullMode::Merge));
    addEntry(SuWindow::tr("&Rebase"), objectPrefix + QStringLiteral("Rebase"), static_cast<int>(SuVcsPullMode::Rebase));

    // Not a fourth mode: it is the way back to the workspace value, which is what a project uses
    // when it carries no override. It belongs to the same exclusive group so exactly one entry
    // describes the state the project is in.
    menu->addSeparator();
    addEntry(SuWindow::tr("Use &Workspace Default"), objectPrefix + QStringLiteral("Default"), -1);

    refreshPullModeMenu(menu, contextPath());
    return menu;
}

void SuWindowPrivate::refreshPullModeMenu(QMenu* menu, const QString& contextPath)
{
    if (!menu)
    {
        return;
    }

    relabelPullModeMenu(menu);

    auto* service = SuServices::get<SuVcsService>();
    const SuVcsPullModeState state = service ? service->pullMode(contextPath) : SuVcsPullModeState {};
    const bool usable = service && state.hasRepository;

    QAction* checked = nullptr;
    if (usable)
    {
        const int wanted = state.projectOverride ? static_cast<int>(state.mode) : -1;
        for (QAction* action : menu->actions())
        {
            if (action->isCheckable() && action->data().toInt() == wanted)
            {
                checked = action;
                break;
            }
        }
    }

    const QSignalBlocker blocker { menu };
    for (QAction* action : menu->actions())
    {
        if (!action->isCheckable())
        {
            continue;
        }
        action->setEnabled(usable);
        action->setChecked(action == checked);
    }

    if (QAction* menuAction = menu->menuAction())
    {
        menuAction->setEnabled(usable);
        menuAction->setStatusTip(
            usable ? (state.projectOverride ?
                          SuWindow::tr("Pull strategy for project %1: %2 (project setting).")
                              .arg(state.projectName, pullModeLabel(state.mode)) :
                          SuWindow::tr("Pull strategy: %1 (workspace default).").arg(pullModeLabel(state.mode))) :
                     SuWindow::tr("Open a file or select a repository first."));
    }
}

void SuWindowPrivate::setupVcsPullModeMenu()
{
    if (vcsPullModeMenu)
    {
        return;
    }

    vcsPullModeMenu = createPullModeMenu(QStringLiteral("vcsPullMode"), owner, [this]()
    {
        return currentVcsContextPath();
    });

    // The menu is rebuilt from contributions whenever they change, so the entry is put back and
    // its state refreshed on every show instead of only once.
    QObject::connect(vcsMenu, &QMenu::aboutToShow, owner, [this]()
    {
        ensureVcsPullModeMenuPlaced();
        refreshPullModeMenu(vcsPullModeMenu, currentVcsContextPath());
    });
}

void SuWindowPrivate::ensureVcsPullModeMenuPlaced()
{
    if (!vcsPullModeMenu)
    {
        return;
    }

    // The submenu sits directly below Pull: it changes what that command does.
    QAction* menuAction = vcsPullModeMenu->menuAction();
    if (vcsMenu->actions().contains(menuAction))
    {
        return;
    }

    const QList<QAction*> actions = vcsMenu->actions();
    QAction* pull = owner->commandAction(QString(SuVcsActionIds::Pull));
    const int index = pull ? actions.indexOf(pull) : -1;
    if (index >= 0 && index + 1 < actions.size())
    {
        vcsMenu->insertMenu(actions.at(index + 1), vcsPullModeMenu);
    }
    else
    {
        vcsMenu->addMenu(vcsPullModeMenu);
    }
}

void SuWindowPrivate::applyVcsPullMode(const QString& contextPath, SuVcsPullMode mode, bool useWorkspaceDefault)
{
    auto* service = SuServices::get<SuVcsService>();
    if (!service)
    {
        return;
    }

    QString error;
    if (!service->setPullMode(contextPath, mode, useWorkspaceDefault, &error))
    {
        QcwNotification notification;
        notification.level = QcwNotification::Level::Warning;
        notification.title = SuWindow::tr("Vcs");
        notification.text = error.isEmpty() ? SuWindow::tr("The pull mode could not be stored.") : error;
        QcwNotificationManager::instance()->post(notification);
    }

    // Pull reads the stored value on its next run, so there is nothing to refresh beyond the
    // check state the caller re-reads after this returns.
}

void SuWindowPrivate::showChanges()
{
    if (owner->revealViewOfType(QString(SuVcsViewTypes::Changes)))
    {
        return;
    }

    QcwNotification notification;
    notification.level = QcwNotification::Level::Information;
    notification.title = SuWindow::tr("Vcs");
    notification.text = SuWindow::tr("The Changes view is not available in this perspective.");
    QcwNotificationManager::instance()->post(notification);
}

void SuWindowPrivate::ensureVcsCommands()
{
    if (vcsCommands)
    {
        return;
    }
    auto* service = SuServices::get<SuVcsService>();
    if (!service)
    {
        return;
    }
    vcsCommands = new SuVcsCommandController { service, pluginManager, QString(SuVcsViewTypes::DiffView),
                                               QString(SuVcsViewTypes::History), owner };
    vcsRepositoryCommands = new SuVcsRepositoryController { service, owner };
    vcsRepositoryCommands->setDiffContext(pluginManager, QString(SuVcsViewTypes::DiffView));
    if (!vcsConnected)
    {
        vcsConnected = true;
        QObject::connect(service, &SuVcsService::repositoryStatusChanged, owner, [this](const SuVcsRepositoryStatus&)
        {
            updateVcsActions();
        });
        QObject::connect(service, &SuVcsService::repositoriesChanged, owner, [this]()
        {
            updateVcsActions();
        });
    }
}

QString SuWindowPrivate::currentVcsPath() const
{
    QcwView* view = owner->currentView();
    if (auto* editor = qobject_cast<SuEditor*>(view))
    {
        // A historical snapshot has a pseudo path; file commands must not target it.
        return editor->isSnapshot() ? QString {} : editor->filePath();
    }
    if (auto* project = qobject_cast<SuProjectView*>(view); project && project->currentIsFile())
    {
        return project->currentPath();
    }
    if (auto* diff = qobject_cast<SuVcsDiffView*>(view))
    {
        // A comparison keeps the file it shows as the command context.
        return diff->rightSide().path;
    }
    if (auto* history = qobject_cast<SuVcsHistoryTarget*>(view))
    {
        // The History view is about one file, so the Vcs menu keeps working while it is current.
        return history->path();
    }
    return {};
}

bool SuWindowPrivate::canVcsCommandOn(const QString& path, VcsCommand command)
{
    ensureVcsCommands();
    if (!vcsCommands || path.isEmpty())
    {
        return false;
    }
    switch (command)
    {
    case VcsCommand::Diff:
        return vcsCommands->canDiff(path);
    case VcsCommand::Log:
        return vcsCommands->canLog(path);
    case VcsCommand::Annotate:
        return vcsCommands->canAnnotate(path);
    case VcsCommand::Stage:
        return vcsCommands->canStage(path);
    case VcsCommand::Unstage:
        return vcsCommands->canUnstage(path);
    case VcsCommand::Revert:
        return vcsCommands->canRevert(path);
    }
    return false;
}

bool SuWindowPrivate::canVcsCommand(VcsCommand command)
{
    return canVcsCommandOn(currentVcsPath(), command);
}

void SuWindowPrivate::runVcsCommandOn(const QString& path, VcsCommand command)
{
    ensureVcsCommands();
    if (!vcsCommands || path.isEmpty())
    {
        return;
    }
    switch (command)
    {
    case VcsCommand::Diff:
        vcsCommands->diff(owner, path);
        break;
    case VcsCommand::Log:
        vcsCommands->log(owner, path);
        break;
    case VcsCommand::Annotate:
        vcsCommands->annotate(owner, path);
        break;
    case VcsCommand::Stage:
        vcsCommands->stage(owner, path);
        break;
    case VcsCommand::Unstage:
        vcsCommands->unstage(owner, path);
        break;
    case VcsCommand::Revert:
        vcsCommands->revert(owner, path);
        break;
    }
}

void SuWindowPrivate::runVcsCommand(VcsCommand command)
{
    runVcsCommandOn(currentVcsPath(), command);
}

void SuWindowPrivate::updateVcsActions()
{
    for (auto* handler : std::as_const(vcsFileHandlers))
    {
        if (handler)
        {
            handler->notifyStateChanged();
        }
    }
    for (auto* handler : std::as_const(vcsRepositoryHandlers))
    {
        if (handler)
        {
            handler->notifyStateChanged();
        }
    }
}

QString SuWindowPrivate::currentVcsContextPath() const
{
    const QString path = currentVcsPath();
    if (!path.isEmpty())
    {
        return path;
    }
    // Repository commands accept a directory context too: a selected project/folder in the
    // ProjectView names the repository even when no file row is current.
    QcwView* view = owner->currentView();
    if (auto* project = qobject_cast<SuProjectView*>(view))
    {
        return project->currentPath();
    }
    // The Changes panel knows the repository of its current row, which gives the Vcs menu a
    // target in multi-repository workspaces.
    if (auto* changes = qobject_cast<SuVcsChangesTarget*>(view))
    {
        return changes->currentRepositoryRoot();
    }
    if (auto* history = qobject_cast<SuVcsHistoryTarget*>(view))
    {
        return history->repositoryRoot();
    }
    return {};
}

bool SuWindowPrivate::canRepositoryCommand(RepositoryCommand command)
{
    return canRepositoryCommandOn(command, currentVcsContextPath());
}

bool SuWindowPrivate::canRepositoryCommandOn(RepositoryCommand command, const QString& contextPath)
{
    ensureVcsCommands();
    if (!vcsRepositoryCommands)
    {
        return false;
    }
    const QString context = contextPath;
    switch (command)
    {
    case RepositoryCommand::Fetch:
        return vcsRepositoryCommands->canStartRemote(context);
    case RepositoryCommand::Pull:
    case RepositoryCommand::Push:
        // Pulling or pushing while a merge/rebase is in progress would work on a half-done
        // repository; wait until the integration is finished or aborted. A second network
        // command on the same repository is refused until the first finishes.
        return vcsRepositoryCommands->canStartRemote(context) && vcsRepositoryCommands->canIntegrate(context);
    case RepositoryCommand::MergeBranch:
    case RepositoryCommand::RebaseOnto:
        return vcsRepositoryCommands->canIntegrate(context);
    case RepositoryCommand::ContinueRebase:
        return vcsRepositoryCommands->canContinueRebase(context);
    case RepositoryCommand::SkipRebase:
        return vcsRepositoryCommands->canSkipRebase(context);
    case RepositoryCommand::AbortRebase:
        return vcsRepositoryCommands->canAbortRebase(context);
    case RepositoryCommand::AbortMerge:
        return vcsRepositoryCommands->canAbortMerge(context);
    case RepositoryCommand::ManageStashes:
        return vcsRepositoryCommands->canRemote(context);
    case RepositoryCommand::StashPop:
        return vcsRepositoryCommands->canStash(context);
    case RepositoryCommand::RepositoryHistory:
        return vcsCommands && vcsCommands->canRepositoryLog(context);
    case RepositoryCommand::SwitchBranch:
        return vcsRepositoryCommands->canSwitchBranch(context);
    case RepositoryCommand::NewBranch:
        return vcsRepositoryCommands->canCreateBranch(context);
    case RepositoryCommand::AmendCommit:
        return vcsRepositoryCommands->canAmend(context);
    case RepositoryCommand::ContinueOperation:
        return vcsRepositoryCommands->canContinueCommitAction(context);
    case RepositoryCommand::AbortOperation:
        return vcsRepositoryCommands->canAbortCommitAction(context);
    case RepositoryCommand::ManageTags:
        return vcsRepositoryCommands->canManageTags(context);
    }
    return false;
}

void SuWindowPrivate::runRepositoryCommand(RepositoryCommand command)
{
    runRepositoryCommandOn(command, currentVcsContextPath());
}

void SuWindowPrivate::runRepositoryCommandOn(RepositoryCommand command, const QString& contextPath)
{
    ensureVcsCommands();
    if (!vcsRepositoryCommands)
    {
        return;
    }
    const QString context = contextPath;
    switch (command)
    {
    case RepositoryCommand::Fetch:
        revealVcsConsole(owner);
        vcsRepositoryCommands->fetch(owner, context);
        break;
    case RepositoryCommand::Pull:
        revealVcsConsole(owner);
        vcsRepositoryCommands->pull(owner, context);
        break;
    case RepositoryCommand::Push:
        revealVcsConsole(owner);
        vcsRepositoryCommands->push(owner, context);
        break;
    case RepositoryCommand::MergeBranch:
        vcsRepositoryCommands->mergeBranch(owner, context);
        break;
    case RepositoryCommand::RebaseOnto:
        vcsRepositoryCommands->rebaseOnto(owner, context);
        break;
    case RepositoryCommand::ContinueRebase:
        vcsRepositoryCommands->continueRebase(owner, context);
        break;
    case RepositoryCommand::SkipRebase:
        vcsRepositoryCommands->skipRebase(owner, context);
        break;
    case RepositoryCommand::AbortRebase:
        vcsRepositoryCommands->abortRebase(owner, context);
        break;
    case RepositoryCommand::AbortMerge:
        vcsRepositoryCommands->abortMerge(owner, context);
        break;
    case RepositoryCommand::ManageStashes:
        vcsRepositoryCommands->openStashes(owner, context);
        break;
    case RepositoryCommand::StashPop:
        vcsRepositoryCommands->stashPop(owner, context);
        break;
    case RepositoryCommand::RepositoryHistory:
        if (vcsCommands)
        {
            vcsCommands->logRepository(owner, context);
        }
        break;
    case RepositoryCommand::SwitchBranch:
        vcsRepositoryCommands->switchBranch(owner, context);
        break;
    case RepositoryCommand::NewBranch:
        vcsRepositoryCommands->createBranch(owner, context);
        break;
    case RepositoryCommand::AmendCommit:
        vcsRepositoryCommands->amendCommit(owner, context);
        break;
    case RepositoryCommand::ContinueOperation:
        vcsRepositoryCommands->continueCommitAction(owner, context);
        break;
    case RepositoryCommand::AbortOperation:
        vcsRepositoryCommands->abortCommitAction(owner, context);
        break;
    case RepositoryCommand::ManageTags:
        vcsRepositoryCommands->manageTags(owner, context);
        break;
    }
}

void SuWindowPrivate::relabelVcsContextActions(const QList<QAction*>& actions)
{
    if (actions.size() != 6)
    {
        return;
    }

    actions[0]->setText(SuWindow::tr("Diff"));
    actions[1]->setText(SuWindow::tr("Log"));
    actions[2]->setText(SuWindow::tr("Annotate"));
    actions[3]->setText(SuWindow::tr("Stage"));
    actions[4]->setText(SuWindow::tr("Unstage"));
    actions[5]->setText(SuWindow::tr("Revert..."));
}

QString SuWindowPrivate::repositoryContextLabel(RepositoryCommand command) const
{
    switch (command)
    {
    case RepositoryCommand::RepositoryHistory:
        return SuWindow::tr("Repository History");
    case RepositoryCommand::AmendCommit:
        return SuWindow::tr("Amend Last Commit...");
    case RepositoryCommand::SwitchBranch:
        return SuWindow::tr("Switch Branch...");
    case RepositoryCommand::NewBranch:
        return SuWindow::tr("New Branch...");
    case RepositoryCommand::Fetch:
        return SuWindow::tr("Fetch");
    case RepositoryCommand::Pull:
        return SuWindow::tr("Pull");
    case RepositoryCommand::Push:
        return SuWindow::tr("Push");
    case RepositoryCommand::MergeBranch:
        return SuWindow::tr("Merge Branch...");
    case RepositoryCommand::RebaseOnto:
        return SuWindow::tr("Rebase onto Branch...");
    case RepositoryCommand::ContinueOperation:
        return SuWindow::tr("Continue Operation");
    case RepositoryCommand::AbortOperation:
        return SuWindow::tr("Abort Operation");
    case RepositoryCommand::ManageStashes:
        return SuWindow::tr("Stashes...");
    case RepositoryCommand::ManageTags:
        return SuWindow::tr("Tags...");
    default:
        return {};
    }
}

void SuWindowPrivate::relabelRepositoryContextMenu(QMenu* menu)
{
    if (!menu)
    {
        return;
    }

    menu->setTitle(SuWindow::tr("Git Repository"));
    for (QAction* action : menu->actions())
    {
        if (!action->data().isValid())
        {
            continue;
        }
        action->setText(repositoryContextLabel(static_cast<RepositoryCommand>(action->data().toInt())));
    }
}

QList<QAction*> SuWindowPrivate::createVcsContextActions(QMenu* menu, const QString& path)
{
    if (!menu)
    {
        return {};
    }
    QList<QAction*> actions;
    actions.append(menu->addAction(SuIcons::icon(SuIconNames::Diff), QString()));
    actions.append(menu->addAction(SuIcons::icon(SuIconNames::History), QString()));
    actions.append(menu->addAction(SuIcons::icon(SuIconNames::Note), QString()));
    actions.append(menu->addAction(SuIcons::icon(SuIconNames::Add), QString()));
    actions.append(menu->addAction(SuIcons::icon(SuIconNames::Remove), QString()));
    actions.append(menu->addAction(SuIcons::icon(SuIconNames::Undo), QString()));
    relabelVcsContextActions(actions);
    updateVcsContextActions(actions, path);
    return actions;
}

void SuWindowPrivate::updateVcsContextActions(const QList<QAction*>& actions, const QString& path)
{
    if (actions.size() != 6)
    {
        return;
    }
    const bool hasPath = !path.isEmpty();
    ensureVcsCommands();
    actions[0]->setEnabled(hasPath && vcsCommands && vcsCommands->canDiff(path));
    actions[1]->setEnabled(hasPath && vcsCommands && vcsCommands->canLog(path));
    actions[2]->setEnabled(hasPath && vcsCommands && vcsCommands->canAnnotate(path));
    actions[3]->setEnabled(hasPath && vcsCommands && vcsCommands->canStage(path));
    actions[4]->setEnabled(hasPath && vcsCommands && vcsCommands->canUnstage(path));
    actions[5]->setEnabled(hasPath && vcsCommands && vcsCommands->canRevert(path));
}

void SuWindowPrivate::connectVcsEditorService()
{
    if (vcsEditorConnected)
    {
        return;
    }
    auto* editors = SuServices::get<SuEditorService>();
    if (!editors)
    {
        return;
    }
    vcsEditorConnected = true;
    QObject::connect(editors, &SuEditorService::fileOpened, owner, [this](const QString&)
    {
        attachVcsContextMenus();
        updateVcsActions();
    });
}

void SuWindowPrivate::attachVcsContextMenus()
{
    if (closing)
    {
        return;
    }

    ensureVcsCommands();
    connectVcsEditorService();
    if (!vcsCommands)
    {
        return;
    }

    for (QcwView* view : owner->allViews())
    {
        if (!view)
        {
            continue;
        }
        bool attached = false;
        for (const QPointer<QcwView>& candidate : std::as_const(vcsAttached))
        {
            if (candidate == view)
            {
                attached = true;
                break;
            }
        }
        if (attached)
        {
            continue;
        }

        if (auto* project = qobject_cast<SuProjectView*>(view))
        {
            auto* git = new QMenu { SuWindow::tr("Git"), project };
            const QList<QAction*> actions = createVcsContextActions(git, {});

            QObject::connect(actions[0], &QAction::triggered, owner, [this, project]()
            {
                runVcsCommandOn(project->currentIsFile() ? project->currentPath() : QString {}, VcsCommand::Diff);
            });
            QObject::connect(actions[1], &QAction::triggered, owner, [this, project]()
            {
                runVcsCommandOn(project->currentIsFile() ? project->currentPath() : QString {}, VcsCommand::Log);
            });
            QObject::connect(actions[2], &QAction::triggered, owner, [this, project]()
            {
                runVcsCommandOn(project->currentIsFile() ? project->currentPath() : QString {}, VcsCommand::Annotate);
            });
            QObject::connect(actions[3], &QAction::triggered, owner, [this, project]()
            {
                runVcsCommandOn(project->currentIsFile() ? project->currentPath() : QString {}, VcsCommand::Stage);
            });
            QObject::connect(actions[4], &QAction::triggered, owner, [this, project]()
            {
                runVcsCommandOn(project->currentIsFile() ? project->currentPath() : QString {}, VcsCommand::Unstage);
            });
            QObject::connect(actions[5], &QAction::triggered, owner, [this, project]()
            {
                runVcsCommandOn(project->currentIsFile() ? project->currentPath() : QString {}, VcsCommand::Revert);
            });
            QObject::connect(git, &QMenu::aboutToShow, owner, [this, project, actions]()
            {
                updateVcsContextActions(actions, project->currentIsFile() ? project->currentPath() : QString {});
            });
            // Repository-level commands are also available on a project/directory row, where
            // the file-level submenu has nothing to act on.
            auto* repositoryMenu = new QMenu { SuWindow::tr("Git Repository"), project };
            const struct
            {
                RepositoryCommand command;
                QIcon icon;
            } repositoryEntries[] = {
                { RepositoryCommand::RepositoryHistory, SuIcons::icon(SuIconNames::History) },
                { RepositoryCommand::AmendCommit, SuIcons::icon(SuIconNames::GitCommit) },
                { RepositoryCommand::SwitchBranch, SuIcons::icon(SuIconNames::GitBranch) },
                { RepositoryCommand::NewBranch, SuIcons::icon(SuIconNames::GitBranch) },
                { RepositoryCommand::Fetch, SuIcons::icon(SuIconNames::GitFetch) },
                { RepositoryCommand::Pull, SuIcons::icon(SuIconNames::RepoPull) },
                { RepositoryCommand::Push, SuIcons::icon(SuIconNames::RepoPush) },
                { RepositoryCommand::MergeBranch, SuIcons::icon(SuIconNames::GitMerge) },
                { RepositoryCommand::RebaseOnto, SuIcons::icon(SuIconNames::GitBranch) },
                { RepositoryCommand::ContinueOperation, SuIcons::icon(SuIconNames::DebugContinue) },
                { RepositoryCommand::AbortOperation, SuIcons::icon(SuIconNames::Clear) },
                { RepositoryCommand::ManageStashes, SuIcons::icon(SuIconNames::GitStash) },
                { RepositoryCommand::ManageTags, SuIcons::icon(SuIconNames::Tag) },
            };
            QAction* pullEntry = nullptr;
            for (const auto& entry : repositoryEntries)
            {
                QAction* action = repositoryMenu->addAction(entry.icon, repositoryContextLabel(entry.command));
                action->setData(int(entry.command));
                if (entry.command == RepositoryCommand::Pull)
                {
                    pullEntry = action;
                }
                QObject::connect(action, &QAction::triggered, owner, [this, project, command = entry.command]()
                {
                    runRepositoryCommandOn(command, project->currentPath());
                });
            }

            // The pull strategy belongs to this project, so the project's own menu offers it too,
            // directly below Pull; the entries act on the row that was right-clicked rather than
            // on whatever the current view happens to show.
            auto* projectPullMode = createPullModeMenu(QStringLiteral("projectPullMode"), project, [this, project]()
            {
                return project->currentPath();
            });
            if (pullEntry)
            {
                const QList<QAction*> entries = repositoryMenu->actions();
                const int pullIndex = entries.indexOf(pullEntry);
                if (pullIndex >= 0 && pullIndex + 1 < entries.size())
                {
                    repositoryMenu->insertMenu(entries.at(pullIndex + 1), projectPullMode);
                }
                else
                {
                    repositoryMenu->addMenu(projectPullMode);
                }
            }
            else
            {
                repositoryMenu->addMenu(projectPullMode);
            }

            QObject::connect(repositoryMenu, &QMenu::aboutToShow, owner,
                             [this, project, repositoryMenu, projectPullMode]()
            {
                const QString path = project->currentPath();
                for (QAction* action : repositoryMenu->actions())
                {
                    if (!action->data().isValid())
                    {
                        // The Pull Mode submenu has no command of its own; it refreshes itself.
                        continue;
                    }
                    const auto command = static_cast<RepositoryCommand>(action->data().toInt());
                    action->setEnabled(canRepositoryCommandOn(command, path));
                }
                refreshPullModeMenu(projectPullMode, path);
            });
            project->addContextMenuSection(QString {}, { git->menuAction(), repositoryMenu->menuAction() });
            QObject::connect(project, &SuProjectView::contextMenuAboutToShow, owner,
                             [this, git, repositoryMenu, projectPullMode, actions](QMenu*, const QString&, bool)
            {
                git->setTitle(SuWindow::tr("Git"));
                relabelVcsContextActions(actions);
                relabelRepositoryContextMenu(repositoryMenu);
                relabelPullModeMenu(projectPullMode);
            });
            vcsAttached.append(view);
        }
        else if (auto* editor = qobject_cast<SuEditor*>(view))
        {
            QObject::connect(editor, &SuEditor::contextMenuAboutToShow, owner,
                             [this, editor](QMenu* menu, const QString& editorPath)
            {
                auto* git = menu->addMenu(SuWindow::tr("Git"));
                const QList<QAction*> actions = createVcsContextActions(git, editorPath);
                QObject::connect(actions[0], &QAction::triggered, owner, [this, editorPath]()
                {
                    runVcsCommandOn(editorPath, VcsCommand::Diff);
                });
                QObject::connect(actions[1], &QAction::triggered, owner, [this, editorPath]()
                {
                    runVcsCommandOn(editorPath, VcsCommand::Log);
                });
                QObject::connect(actions[2], &QAction::triggered, owner, [this, editorPath]()
                {
                    runVcsCommandOn(editorPath, VcsCommand::Annotate);
                });
                QObject::connect(actions[3], &QAction::triggered, owner, [this, editorPath]()
                {
                    runVcsCommandOn(editorPath, VcsCommand::Stage);
                });
                QObject::connect(actions[4], &QAction::triggered, owner, [this, editorPath]()
                {
                    runVcsCommandOn(editorPath, VcsCommand::Unstage);
                });
                QObject::connect(actions[5], &QAction::triggered, owner, [this, editorPath]()
                {
                    runVcsCommandOn(editorPath, VcsCommand::Revert);
                });

                // Annotate is a view state; offer the way back at the top level of the editor's
                // context menu so it is visible without opening the Git submenu.
                if (!editor->inlineAnnotations(QStringLiteral("vcs")).isEmpty())
                {
                    menu->addSeparator();
                    QAction* hideAnnotations =
                        menu->addAction(SuIcons::icon(SuIconNames::Close), SuWindow::tr("Hide Annotations"));
                    QObject::connect(hideAnnotations, &QAction::triggered, editor, [editor]()
                    {
                        editor->clearInlineAnnotations(QStringLiteral("vcs"));
                    });
                    QAction* showCommit = menu->addAction(SuIcons::icon(SuIconNames::History),
                                                          SuWindow::tr("Show Annotating Commit in History"));
                    QObject::connect(showCommit, &QAction::triggered, owner, [this, editor]()
                    {
                        if (!vcsCommands)
                        {
                            return;
                        }
                        vcsCommands->showCommitInHistory(owner, editor, editor->currentBlock());
                    });
                }
            });
            vcsAttached.append(view);
        }
    }
}

QT_END_NAMESPACE
