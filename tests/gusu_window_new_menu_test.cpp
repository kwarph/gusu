// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// The File > New submenu: Project..., File..., Folder..., in that order, all contributed by the
// window and enabled by the current view.

#include "SuEditorActionIds.h"
#include "SuIconNames.h"
#include "SuIcons.h"
#include "SuNavigateActionIds.h"
#include "SuProcessStatusWidget.h"
#include "SuProjectManager.h"
#include "SuVcsActionIds.h"
#include "SuWindow.h"
#include "SuWindowActionIds.h"
#include "SuWorkspacePaths.h"

#include <QAction>
#include <QApplication>
#include <QcwWindowActionIds.h>
#include <QDir>
#include <QFile>
#include <QBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QMenuBar>
#include <QSettings>
#include <QStatusBar>
#include <QToolBar>
#include <QTemporaryDir>
#include <QTextStream>

namespace
{
int failures = 0;

void check(bool condition, const QString& message)
{
    QTextStream stream { condition ? stdout : stderr };
    stream << (condition ? "ok: " : "FAIL: ") << message << '\n';
    if (!condition)
    {
        ++failures;
    }
}
} // namespace

int main(int argc, char** argv)
{
    // The workspace fixture lives below the application configuration location; keep the test
    // from writing into the developer's real configuration directory.
    QTemporaryDir configHome;
    qputenv("XDG_CONFIG_HOME", configHome.path().toUtf8());

    QApplication app { argc, argv };
    QCoreApplication::setApplicationName(QStringLiteral("gusu-window-new-menu-test"));
    QCoreApplication::setOrganizationName(QStringLiteral("gusu"));

    const QString workspaceName = QStringLiteral("window-menu-test");
    QString workspaceError;
    check(SuWorkspacePaths::ensure(workspaceName, &workspaceError),
          QStringLiteral("the workspace fixture is available: %1").arg(workspaceError));
    check(SuProjectManager::instance()->initialize(workspaceName, &workspaceError),
          QStringLiteral("the project manager opens the workspace fixture: %1").arg(workspaceError));

    SuWindow window;
    window.setId(QStringLiteral("menu-test"));
    window.setupUi();

    // The Vcs and Navigate menus are window-level: a plain SuWindow (no C++ window subclass)
    // already carries them, with the language-neutral commands only.
    auto* navigate = window.menu(QString(SuNavigateActionIds::NavigateMenu));
    auto* vcs = window.menu(QString(SuVcsActionIds::VcsMenu));
    check(navigate != nullptr && vcs != nullptr, QStringLiteral("SuWindow creates the Navigate and Vcs menus"));
    if (navigate && vcs)
    {
        const auto commandIndex = [&window](QMenu* menu, QLatin1String id)
        {
            return menu->actions().indexOf(window.commandAction(QString(id)));
        };
        const int definition = commandIndex(navigate, SuEditorActionIds::GoToDefinition);
        const int goToLine = commandIndex(navigate, SuNavigateActionIds::GoToLine);
        const int back = commandIndex(navigate, SuNavigateActionIds::Back);
        const int forward = commandIndex(navigate, SuNavigateActionIds::Forward);
        const int previousEdit = commandIndex(navigate, SuNavigateActionIds::PreviousEdit);
        const int nextEdit = commandIndex(navigate, SuNavigateActionIds::NextEdit);
        check(definition >= 0 && goToLine > definition && back > goToLine && forward > back && previousEdit > forward &&
                  nextEdit > previousEdit,
              QStringLiteral("the base window contributes the common Navigate commands in order"));
        check(!navigate->actions().contains(window.commandAction(QString(SuNavigateActionIds::SwitchHeaderSource))),
              QStringLiteral("the base window does not add the C++-specific Switch Header/Source"));
        check(commandIndex(vcs, SuVcsActionIds::ShowChanges) >= 0 && commandIndex(vcs, SuVcsActionIds::DiffFile) >= 0 &&
                  commandIndex(vcs, SuVcsActionIds::LogFile) >= 0,
              QStringLiteral("the base window contributes the Vcs commands"));
        const auto menuIndex = [&window](QMenu* menu)
        {
            return window.menuBar()->actions().indexOf(menu->menuAction());
        };
        check(menuIndex(navigate) >= 0 && menuIndex(navigate) < menuIndex(vcs) &&
                  menuIndex(vcs) < menuIndex(window.menu(QcwWindowActionIds::MenuWindow)),
              QStringLiteral("Navigate sits before Vcs and Vcs before Window"));
    }

    struct SaveIcon
    {
        QLatin1String command;
        QLatin1String icon;
    };
    const SaveIcon saveIcons[] = {
        { QcwWindowActionIds::ActionSave, SuIconNames::Save },
        { QcwWindowActionIds::ActionSaveAs, SuIconNames::SaveAs },
        { QcwWindowActionIds::ActionSaveAll, SuIconNames::SaveAll },
    };
    for (const SaveIcon& entry : saveIcons)
    {
        QAction* action = window.commandAction(QString(entry.command));
        check(action != nullptr && !action->icon().isNull(), QStringLiteral("%1 has an icon").arg(entry.command));
        if (action)
        {
            check(action->icon().pixmap(16, 16).toImage() == SuIcons::icon(entry.icon).pixmap(16, 16).toImage(),
                  QStringLiteral("%1 uses the codicon %2").arg(entry.command, entry.icon));
        }
    }

    auto* workspaceLabel = window.findChild<QLabel*>(QStringLiteral("workspaceStatusLabel"));
    check(workspaceLabel != nullptr, QStringLiteral("the status bar carries a workspace label"));
    if (workspaceLabel)
    {
        check(workspaceLabel->text() == QStringLiteral("Workspace [window-menu-test]"),
              QStringLiteral("the label names the current workspace"));
        check(workspaceLabel->toolTip() == SuWorkspacePaths::pathFor(workspaceName),
              QStringLiteral("the label tooltip is the workspace directory"));
    }

    // The label sits immediately left of the Perspective toolbar in the status bar.
    window.show();
    QCoreApplication::processEvents();
    auto* languageStatus = window.findChild<SuProcessStatusWidget*>(QStringLiteral("languageServerStatusWidget"));
    auto* processStatus = window.findChild<SuProcessStatusWidget*>(QStringLiteral("processStatusWidget"));
    check(languageStatus && processStatus && languageStatus->isVisible() && processStatus->isVisible(),
          QStringLiteral("both process indicators stay visible on an idle status bar"));
    const QList<QToolBar*> statusToolBars = window.statusBar()->findChildren<QToolBar*>(Qt::FindDirectChildrenOnly);
    check(statusToolBars.size() == 1, QStringLiteral("the Perspective toolbar lives in the status bar"));
    if (workspaceLabel && statusToolBars.size() == 1)
    {
        const int labelX = workspaceLabel->mapTo(window.statusBar(), QPoint(0, 0)).x();
        const int toolBarX = statusToolBars.first()->mapTo(window.statusBar(), QPoint(0, 0)).x();
        check(labelX < toolBarX && workspaceLabel->isVisible(),
              QStringLiteral("the workspace label is visible before the Perspective toolbar"));
    }

    QMenu* newMenu = window.newMenu();
    check(newMenu != nullptr, QStringLiteral("the window owns the New submenu"));

    QStringList labels;
    if (newMenu)
    {
        for (QAction* action : newMenu->actions())
        {
            if (!action->isSeparator())
            {
                labels.append(action->text());
            }
        }
    }

    check(labels.size() == 3,
          QStringLiteral("the New submenu has three entries: %1").arg(labels.join(QLatin1Char { '|' })));
    check(!labels.isEmpty() && labels.value(0).contains(QStringLiteral("Project")),
          QStringLiteral("Project... comes first"));
    check(labels.size() > 1 && labels.value(1).contains(QStringLiteral("File")),
          QStringLiteral("File... follows Project..."));
    check(labels.size() > 2 && labels.value(2).contains(QStringLiteral("Folder")),
          QStringLiteral("Folder... follows File..."));

    check(window.commandAction(QStringLiteral("gusu/Edit/definition")) != nullptr,
          QStringLiteral("the window registers Go to Definition"));
    check(window.commandAction(QStringLiteral("gusu/Edit/completion")) != nullptr,
          QStringLiteral("the window registers Completion"));
    check(window.commandAction(QStringLiteral("gusu/Edit/references")) != nullptr,
          QStringLiteral("the window registers Find References"));
    check(window.commandAction(QStringLiteral("gusu/Edit/rename")) != nullptr,
          QStringLiteral("the window registers Rename Symbol"));
    check(window.commandAction(QStringLiteral("gusu/Edit/formatDocument")) != nullptr,
          QStringLiteral("the window registers Format"));
    check(window.commandAction(QStringLiteral("gusu/Edit/codeActions")) != nullptr,
          QStringLiteral("the window registers Code Actions"));
    check(window.commandAction(QStringLiteral("gusu/Edit/nextProblem")) != nullptr,
          QStringLiteral("the window registers Next Problem"));
    check(window.commandAction(QStringLiteral("gusu/Edit/previousProblem")) != nullptr,
          QStringLiteral("the window registers Previous Problem"));
    check(!window.isCommandEnabled(QStringLiteral("gusu/Edit/definition")),
          QStringLiteral("the definition command is disabled without a view handler"));
    check(!window.isCommandEnabled(QStringLiteral("gusu/Edit/references")),
          QStringLiteral("the references command is disabled without a view handler"));
    if (QAction* references = window.commandAction(QStringLiteral("gusu/Edit/references")))
    {
        check(references->shortcut() == QKeySequence { QStringLiteral("Shift+F12") },
              QStringLiteral("Find References is bound to Shift+F12"));
    }
    if (QAction* rename = window.commandAction(QStringLiteral("gusu/Edit/rename")))
    {
        check(rename->shortcut() == QKeySequence { Qt::Key_F2 }, QStringLiteral("Rename Symbol is bound to F2"));
    }
    if (QAction* format = window.commandAction(QStringLiteral("gusu/Edit/formatDocument")))
    {
        check(format->text().remove(QLatin1Char('&')) == QStringLiteral("Format"),
              QStringLiteral("the merged format action is labelled Format"));
        check(format->shortcut() == QKeySequence { QStringLiteral("Ctrl+Shift+I") },
              QStringLiteral("Format is bound to Ctrl+Shift+I"));
    }
    if (QAction* codeActions = window.commandAction(QStringLiteral("gusu/Edit/codeActions")))
    {
        check(codeActions->shortcut() == QKeySequence { QStringLiteral("Ctrl+.") },
              QStringLiteral("Code Actions is bound to Ctrl+."));
    }
    if (QAction* nextProblem = window.commandAction(QStringLiteral("gusu/Edit/nextProblem")))
    {
        check(nextProblem->shortcut() == QKeySequence { QStringLiteral("F8") },
              QStringLiteral("Next Problem is bound to F8"));
    }
    if (QAction* previousProblem = window.commandAction(QStringLiteral("gusu/Edit/previousProblem")))
    {
        check(previousProblem->shortcut() == QKeySequence { QStringLiteral("Shift+F8") },
              QStringLiteral("Previous Problem is bound to Shift+F8"));
    }

    check(window.commandAction(QStringLiteral("gusu/Edit/findInFiles")) != nullptr,
          QStringLiteral("the window registers Find in Files"));
    check(!window.isCommandEnabled(QStringLiteral("gusu/Edit/findInFiles")),
          QStringLiteral("Find in Files is disabled without the search service and an open project"));
    if (QAction* findInFiles = window.commandAction(QStringLiteral("gusu/Edit/findInFiles")))
    {
        check(findInFiles->shortcut() == QKeySequence { QStringLiteral("Ctrl+Shift+F") },
              QStringLiteral("Find in Files is bound to Ctrl+Shift+F"));
    }

    check(window.commandAction(QString(SuWindowActionIds::OpenFileCommand)) != nullptr,
          QStringLiteral("the window registers Open File"));
    if (QAction* openFile = window.commandAction(QString(SuWindowActionIds::OpenFileCommand)))
    {
        check(openFile->shortcut() == QKeySequence::Open,
              QStringLiteral("Open File is bound to the platform Open shortcut"));
    }

    // Open Recent Files: a persisted list becomes one action per file plus Clear History last.
    QTemporaryDir temporary;
    check(temporary.isValid(), QStringLiteral("a temporary directory is available for recent files"));
    const QString recentPath = QDir { temporary.path() }.filePath(QStringLiteral("recent.cpp"));
    QFile recentFile { recentPath };
    check(recentFile.open(QIODevice::WriteOnly), QStringLiteral("the recent-file fixture is writable"));
    recentFile.write("int recent;\n");
    recentFile.close();

    QSettings settings;
    settings.setValue(QStringLiteral("gusu/editor/recentFiles"), QStringList { recentPath });
    settings.sync();

    QMenu* fileMenu = window.menu(QStringLiteral("File"));
    check(fileMenu != nullptr, QStringLiteral("the window has a File menu"));
    if (fileMenu)
    {
        QMetaObject::invokeMethod(fileMenu, "aboutToShow", Qt::DirectConnection);

        QStringList fileLabels;
        QMenu* recentMenu = nullptr;
        for (QAction* action : fileMenu->actions())
        {
            if (action->isSeparator())
            {
                continue;
            }
            fileLabels.append(action->text());
            if (action->menu() && action->menu()->objectName() == QString(SuWindowActionIds::OpenRecentMenu))
            {
                recentMenu = action->menu();
            }
        }

        check(fileLabels.contains(QStringLiteral("&Open File...")),
              QStringLiteral("the File menu contains Open File: %1").arg(fileLabels.join(QLatin1Char { '|' })));
        check(recentMenu != nullptr, QStringLiteral("the File menu contains Open Recent Files"));
        if (recentMenu)
        {
            const QList<QAction*> recentActions = recentMenu->actions();
            check(!recentActions.isEmpty() && recentActions.constLast()->text() == QStringLiteral("Clear History"),
                  QStringLiteral("Clear History is the last entry of Open Recent Files"));
            bool sawFile = false;
            for (QAction* action : recentActions)
            {
                if (QDir::fromNativeSeparators(action->data().toString()) == QDir::fromNativeSeparators(recentPath))
                {
                    sawFile = true;
                }
            }
            check(sawFile, QStringLiteral("the persisted recent file appears in the submenu"));
        }
    }

    settings.remove(QStringLiteral("gusu/editor/recentFiles"));
    settings.sync();

    return failures == 0 ? 0 : 1;
}
