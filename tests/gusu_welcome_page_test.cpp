// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// The shared-folder welcome page: product identity, quick-start actions, recent files and
// link-styled Help actions.

#include "SuProductInfo.h"
#include "SuProjectManager.h"
#include "SuWindow.h"
#include "SuWelcomePage.h"
#include "SuWorkspacePaths.h"
#include "TestPluginPaths.h"

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QLabel>
#include <QListWidget>
#include <QPalette>
#include <QPushButton>
#include <QTemporaryDir>
#include <QTextStream>

#include <QcwSettings.h>
#include <QcwTabFolder.h>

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

bool writeFile(const QString& path)
{
    QFile file { path };
    return file.open(QIODevice::WriteOnly | QIODevice::Truncate) && file.write("// welcome test\n") > 0;
}

class TestWelcomeWindow final : public SuWindow
{
public:
    using SuWindow::SuWindow;

protected:
    QString welcomeSummary() const override
    {
        return QStringLiteral("A test product summary.");
    }
};
} // namespace

int main(int argc, char** argv)
{
    QTemporaryDir configHome;
    qputenv("XDG_CONFIG_HOME", configHome.path().toUtf8());

    QApplication app { argc, argv };
    QCoreApplication::setApplicationName(QStringLiteral("gusu-welcome-page-test"));
    QApplication::setApplicationDisplayName(QStringLiteral("Gusu Welcome Test"));
    QCoreApplication::setOrganizationName(QStringLiteral("gusu"));
    SuProduct::setInfo(SuProductInfo { QStringLiteral("test"), QStringLiteral("Test") });

    const QString workspaceName = QStringLiteral("welcome-page-test");
    QString error;
    check(SuWorkspacePaths::ensure(workspaceName, &error), QStringLiteral("the workspace fixture is available"));
    check(SuProjectManager::instance()->initialize(workspaceName, &error),
          QStringLiteral("the project manager opens the workspace fixture"));
    check(loadGusuTestPlugin(QDir { QStringLiteral(GUSU_PLUGIN_DIR) }.filePath(QStringLiteral("gsgenericeditor"))),
          QStringLiteral("the generic editor plugin loads"));

    QTemporaryDir filesDirectory;
    const QString firstFile = filesDirectory.path() + QStringLiteral("/alpha.cpp");
    const QString secondFile = filesDirectory.path() + QStringLiteral("/beta.txt");
    check(writeFile(firstFile) && writeFile(secondFile), QStringLiteral("the recent-file fixtures are written"));
    QcwSettings::get().setValue(QStringLiteral("gusu/editor/recentFiles"), QStringList { firstFile, secondFile });
    QcwSettings::get().sync();

    TestWelcomeWindow window;
    window.setId(QStringLiteral("welcome-page-test"));
    window.setupUi();
    window.show();
    QCoreApplication::processEvents();

    auto* shared = window.sharedFolder();
    auto* page = shared ? qobject_cast<SuWelcomePage*>(shared->placeholder()) : nullptr;
    check(shared != nullptr && page != nullptr, QStringLiteral("the shared folder uses the welcome page placeholder"));
    check(shared && shared->currentWidget() == nullptr,
          QStringLiteral("the welcome page is shown while the shared folder has no tabs"));
    if (!page)
    {
        return 1;
    }

    auto* title = page->findChild<QLabel*>(QStringLiteral("welcomeTitle"));
    check(title && title->text() == QStringLiteral("Welcome to Gusu Welcome Test"),
          QStringLiteral("the header names the application"));
    auto* summary = page->findChild<QLabel*>(QStringLiteral("welcomeSummary"));
    check(summary && summary->text() == QStringLiteral("A test product summary."),
          QStringLiteral("the header shows the product summary"));

    const QList<QPushButton*> startButtons = page->findChildren<QPushButton*>(QStringLiteral("welcomeStartButton"));
    check(startButtons.size() == 3, QStringLiteral("Quick Start has New Project, Open File and Find in Files"));
    QStringList startTexts;
    for (QPushButton* button : startButtons)
    {
        startTexts.append(button->text());
    }
    check(startTexts.contains(QStringLiteral("New Project...")) &&
              startTexts.contains(QStringLiteral("Open File...")) &&
              startTexts.contains(QStringLiteral("Find in Files...")),
          QStringLiteral("Quick Start uses the command labels"));

    const QList<QPushButton*> helpButtons = page->findChildren<QPushButton*>(QStringLiteral("welcomeHelpButton"));
    check(helpButtons.size() == 3, QStringLiteral("Help has User Manual, Project Home and Report an Issue"));
    QStringList helpTexts;
    for (QPushButton* button : helpButtons)
    {
        helpTexts.append(button->text());
    }
    check(helpTexts.contains(QStringLiteral("User Manual")) && helpTexts.contains(QStringLiteral("Project Home")) &&
              helpTexts.contains(QStringLiteral("Report an Issue")),
          QStringLiteral("Help uses the project links"));

    bool linkStyle = true;
    for (QPushButton* button : startButtons + helpButtons)
    {
        linkStyle =
            linkStyle && button->isFlat() &&
            button->palette().color(QPalette::Active, QPalette::ButtonText) == button->palette().color(QPalette::Link);
    }
    check(linkStyle, QStringLiteral("Quick Start and Help actions use the flat link style"));

    auto* recent = page->findChild<QListWidget*>(QStringLiteral("welcomeRecentList"));
    check(recent && recent->count() == 2, QStringLiteral("the recent-files list shows the stored files"));
    if (recent && recent->count() == 2)
    {
        check(recent->item(0)->text().contains(QStringLiteral("alpha.cpp")) &&
                  recent->item(0)->text().contains(QStringLiteral(" @ ")) &&
                  recent->item(0)->toolTip() == QDir::toNativeSeparators(firstFile),
              QStringLiteral("a recent row shows the file name and directory with the full path in its tooltip"));
    }
    if (recent)
    {
        const int rowHeight = recent->sizeHintForRow(0);
        const int tenRows = rowHeight * 10 + 2 * recent->frameWidth();
        check(rowHeight > 0 && recent->maximumHeight() == qMax(tenRows, 110),
              QStringLiteral("the recent-files list is limited to ten rows"));
    }
    QLabel* quickStartHeading = nullptr;
    QLabel* recentHeading = nullptr;
    for (QLabel* label : page->findChildren<QLabel*>())
    {
        if (label->text() == QStringLiteral("Quick Start"))
        {
            quickStartHeading = label;
        }
        else if (label->text() == QStringLiteral("Recent Files"))
        {
            recentHeading = label;
        }
    }
    check(quickStartHeading && recentHeading &&
              quickStartHeading->mapTo(page, QPoint(0, 0)).y() ==
                  recentHeading->mapTo(page, QPoint(0, 0)).y(),
          QStringLiteral("the Quick Start and Recent Files headings share a top edge"));
    if (recent && recentHeading)
    {
        const QPoint headingTop = recentHeading->mapTo(page, QPoint(0, 0));
        const QPoint listTop = recent->mapTo(page, QPoint(0, 0));
        const int gap = listTop.y() - (headingTop.y() + recentHeading->height());
        check(gap >= 0 && gap <= 20,
              QStringLiteral("the recent-files list sits just under its heading (gap %1 px)").arg(gap));
    }

    // A session restore rebuilds the shared folder from the saved XML instead of calling
    // createSharedFolder(); the welcome placeholder must still come back with the window.
    const QString statePath = filesDirectory.path() + QStringLiteral("/window.xml");
    check(window.saveStateToFile(statePath), QStringLiteral("the window state is saved"));
    TestWelcomeWindow restored;
    restored.setId(QStringLiteral("welcome-page-test"));
    check(restored.restoreStateFromFile(statePath), QStringLiteral("the window state is restored"));
    QcwTabFolder* restoredShared = restored.sharedFolder();
    auto* restoredPage = restoredShared ? qobject_cast<SuWelcomePage*>(restoredShared->placeholder()) : nullptr;
    check(restoredPage != nullptr, QStringLiteral("the restored shared folder keeps the welcome page placeholder"));
    check(restoredShared && restoredShared->currentWidget() == nullptr,
          QStringLiteral("the restored welcome page is shown while the shared folder has no tabs"));

    return failures == 0 ? 0 : 1;
}
