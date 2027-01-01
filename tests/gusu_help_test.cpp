// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// The Help menu and About dialog: User Manual, About and About Plugins.

#include "TestPluginPaths.h"
#include "SuAboutDialog.h"
#include "SuHelp.h"
#include "SuIconNames.h"
#include "SuIcons.h"
#include "SuProjectManager.h"
#include "SuProductInfo.h"
#include "SuWindow.h"
#include "SuWindowActionIds.h"
#include "SuWorkspacePaths.h"

#include <QAction>
#include <QApplication>
#include <QClipboard>
#include <QCoreApplication>
#include <QDir>
#include <QLabel>
#include <QKeySequence>
#include <QMenu>
#include <QPushButton>
#include <QTabWidget>
#include <QTemporaryDir>
#include <QTextStream>
#include <QTimer>
#include <QTreeWidget>
#include <QTreeWidgetItem>

#include <QcwPluginLoader.h>
#include <QcwPluginManager.h>
#include <QcwWindowActionIds.h>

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

int pluginRowCount(const QTreeWidget* tree)
{
    int count = 0;
    if (!tree)
    {
        return count;
    }
    for (int i = 0; i < tree->topLevelItemCount(); ++i)
    {
        count += tree->topLevelItem(i)->childCount();
    }
    return count;
}
} // namespace

int main(int argc, char** argv)
{
    QTemporaryDir configHome;
    qputenv("XDG_CONFIG_HOME", configHome.path().toUtf8());

    QApplication app { argc, argv };
    QCoreApplication::setApplicationName(QStringLiteral("gusu-help-test"));
    QCoreApplication::setApplicationVersion(QStringLiteral("0.9.1"));
    QApplication::setApplicationDisplayName(QStringLiteral("Gusu Help Test"));
    QCoreApplication::setOrganizationName(QStringLiteral("gusu"));
    SuProduct::setInfo(SuProductInfo { QStringLiteral("cpp"), QStringLiteral("C/C++") });

    const QString workspaceName = QStringLiteral("help-test");
    QString workspaceError;
    check(SuWorkspacePaths::ensure(workspaceName, &workspaceError),
          QStringLiteral("the workspace fixture is available: %1").arg(workspaceError));
    check(SuProjectManager::instance()->initialize(workspaceName, &workspaceError),
          QStringLiteral("the project manager opens the workspace fixture"));

    const QString pluginDirectory = QStringLiteral(GUSU_PLUGIN_DIR);
    check(loadGusuTestPlugin(QDir { pluginDirectory }.filePath(QStringLiteral("gsgenericeditor"))),
          QStringLiteral("the generic editor plugin loads"));
    check(pluginManager->size() > 0, QStringLiteral("the loaded plugin is registered"));

    SuAboutDialog dialog;
    check(dialog.objectName() == QStringLiteral("aboutDialog"),
          QStringLiteral("the About dialog has a stable object name"));
    check(dialog.windowTitle() == QStringLiteral("About Gusu Help Test"),
          QStringLiteral("the About dialog names the application"));

    auto* tabs = dialog.findChild<QTabWidget*>(QStringLiteral("aboutTabs"));
    check(tabs != nullptr && tabs == dialog.tabs(), QStringLiteral("the About dialog exposes its tab widget"));
    check(tabs && tabs->count() == 2 && tabs->tabText(0) == QStringLiteral("About") &&
              tabs->tabText(1) == QStringLiteral("Plugins"),
          QStringLiteral("the About dialog has About and Plugins tabs"));
    check(tabs && tabs->currentIndex() == 0, QStringLiteral("the About dialog opens on the About tab"));

    auto* name = dialog.findChild<QLabel*>(QStringLiteral("aboutApplicationName"));
    check(name && name->text() == QStringLiteral("Gusu Help Test"),
          QStringLiteral("the About tab shows the application display name"));
    auto* version = dialog.findChild<QLabel*>(QStringLiteral("aboutVersion"));
    check(version && version->text().contains(QStringLiteral("0.9.1")),
          QStringLiteral("the About tab shows the application version"));
    auto* qt = dialog.findChild<QLabel*>(QStringLiteral("aboutQtValue"));
    check(qt && qt->text().startsWith(QStringLiteral("Qt ")), QStringLiteral("the About tab shows the Qt version"));
    auto* repository = dialog.findChild<QLabel*>(QStringLiteral("aboutRepositoryValue"));
    check(repository && repository->text().contains(QStringLiteral("github.com/kwarph/gusu")),
          QStringLiteral("the About tab links the source repository"));
    auto* tagline = dialog.findChild<QLabel*>(QStringLiteral("aboutTagline"));
    check(tagline && tagline->text().contains(QStringLiteral("C/C++")),
          QStringLiteral("the About tagline uses the process product identity"));

    auto* manualButton = dialog.findChild<QPushButton*>(QStringLiteral("aboutUserManualButton"));
    auto* copyButton = dialog.findChild<QPushButton*>(QStringLiteral("aboutCopyButton"));
    check(manualButton && manualButton->isEnabled(), QStringLiteral("the About dialog offers the user manual"));
    check(copyButton && copyButton->isEnabled(), QStringLiteral("the About dialog offers version information"));
    if (copyButton)
    {
        copyButton->click();
        check(QApplication::clipboard()->text().contains(QStringLiteral("Version 0.9.1")) &&
                  QApplication::clipboard()->text().contains(QStringLiteral("github.com/kwarph/gusu")),
              QStringLiteral("Copy Version Info copies the application version and repository"));
    }

    auto* pluginTree = dialog.findChild<QTreeWidget*>(QStringLiteral("aboutPluginsTree"));
    check(pluginTree != nullptr, QStringLiteral("the Plugins tab has a plugins tree"));
    check(pluginRowCount(pluginTree) == pluginManager->size(),
          QStringLiteral("the Plugins tab lists every loaded plugin"));

    SuAboutDialog pluginsDialog { nullptr, SuAboutDialog::Tab::Plugins };
    check(pluginsDialog.tabs() && pluginsDialog.tabs()->currentIndex() == 1,
          QStringLiteral("Help > About Plugins opens the Plugins tab"));

    const QUrl manualUrl = SuHelp::userManualUrl();
    check(manualUrl == QUrl { QStringLiteral("https://kwarph.github.io/gusu/") },
          QStringLiteral("the manual falls back to the published online manual"));
    check(SuHelp::projectUrl() == QUrl { QStringLiteral("https://github.com/kwarph/gusu") },
          QStringLiteral("the source repository URL is stable"));
    check(SuHelp::issueTrackerUrl() == QUrl { QStringLiteral("https://github.com/kwarph/gusu/issues") },
          QStringLiteral("the issue tracker URL is stable"));

    SuWindow window;
    window.setId(QStringLiteral("help-test"));
    window.setupUi();
    QCoreApplication::processEvents();

    auto* help = window.menu(QString(QcwWindowActionIds::MenuHelp));
    QAction* manualAction = window.commandAction(QString(SuWindowActionIds::UserManualCommand));
    QAction* aboutAction = window.commandAction(QString(QcwWindowActionIds::ActionAbout));
    QAction* pluginsAction = window.commandAction(QString(QcwWindowActionIds::ActionAboutPlugins));
    check(help != nullptr, QStringLiteral("the window has a Help menu"));
    check(manualAction && manualAction->isEnabled(), QStringLiteral("Help > User Manual is enabled"));
    check(manualAction && manualAction->shortcut() == QKeySequence::HelpContents,
          QStringLiteral("Help > User Manual uses the platform Help Contents shortcut"));
    check(aboutAction && aboutAction->isEnabled(), QStringLiteral("Help > About is enabled"));
    check(pluginsAction && pluginsAction->isEnabled(), QStringLiteral("Help > About Plugins is enabled"));
    check(manualAction && !manualAction->icon().isNull() && aboutAction && !aboutAction->icon().isNull(),
          QStringLiteral("the Help actions have icons"));

    if (help && manualAction && aboutAction && pluginsAction)
    {
        const QList<QAction*> actions = help->actions();
        const int manualIndex = actions.indexOf(manualAction);
        const int aboutIndex = actions.indexOf(aboutAction);
        check(manualIndex >= 0 && aboutIndex >= 0 && actions.contains(pluginsAction),
              QStringLiteral("the Help menu holds User Manual, About and About Plugins"));
        check(manualIndex >= 0 && aboutIndex > manualIndex, QStringLiteral("User Manual sits before About"));
    }

    if (aboutAction)
    {
        bool aboutOpened = false;
        QTimer::singleShot(0, &window, [&aboutOpened]()
        {
            auto* dialog = qobject_cast<SuAboutDialog*>(QApplication::activeModalWidget());
            if (dialog)
            {
                aboutOpened = dialog->tabs() && dialog->tabs()->currentIndex() == 0;
                dialog->reject();
            }
        });
        aboutAction->trigger();
        check(aboutOpened, QStringLiteral("Help > About opens the About dialog on the About tab"));
    }
    if (pluginsAction)
    {
        bool pluginsOpened = false;
        QTimer::singleShot(0, &window, [&pluginsOpened]()
        {
            auto* dialog = qobject_cast<SuAboutDialog*>(QApplication::activeModalWidget());
            if (dialog)
            {
                pluginsOpened = dialog->tabs() && dialog->tabs()->currentIndex() == 1;
                dialog->reject();
            }
        });
        pluginsAction->trigger();
        check(pluginsOpened, QStringLiteral("Help > About Plugins opens the About dialog on the Plugins tab"));
    }

    return failures == 0 ? 0 : 1;
}
