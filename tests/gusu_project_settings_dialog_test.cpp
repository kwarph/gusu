// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// SuProjectSettingsDialog: shows exactly the project pages below a group prefix, gives each
// page the project's INI provider and loads it before the page is shown.

#include "SuProject.h"
#include "SuProjectManager.h"
#include "SuProjectPreferences.h"
#include "SuProjectSettingsDialog.h"
#include "SuWorkspacePaths.h"
#include "TestProjectCreator.h"

#include <QApplication>
#include <QSettings>
#include <QTabWidget>
#include <QTemporaryDir>
#include <QTextStream>
#include <QcwPluginManager.h>
#include <QcwPreferencesPage.h>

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

/// A project page that records that it was loaded and writes through its provider.
class TestPage : public QcwPreferencesPage
{
public:
    TestPage(const QString& group, const QString& title, QWidget* parent = nullptr) :
        QcwPreferencesPage { parent }, mGroup { group }, mTitle { title }
    {
    }

    QString settingsGroup() const override
    {
        return mGroup;
    }

    QString name() const override
    {
        return mTitle;
    }

    bool matchesFilter(const QString&) const override
    {
        return true;
    }

    void restoreDefaults() override
    {
    }

    void loadSettings() override
    {
        ++loadCount;
        QSettings store = settings();
        store.setValue(mGroup + QStringLiteral("/loaded"), true);
    }

    int loadCount { 0 };

private:
    QString mGroup;
    QString mTitle;
};
} // namespace

int main(int argc, char** argv)
{
    QApplication app { argc, argv };
    QCoreApplication::setApplicationName(QStringLiteral("gusu-project-settings-dialog-test"));
    QCoreApplication::setOrganizationName(QStringLiteral("gusu"));
    QCoreApplication::setOrganizationDomain(QStringLiteral("gusu.dev"));

    const QString workspaceName = QStringLiteral("project-settings-dialog-%1").arg(QCoreApplication::applicationPid());
    QString error;
    check(SuWorkspacePaths::ensure(workspaceName, &error), QStringLiteral("workspace is created: %1").arg(error));

    TestProjectCreator creator;
    check(QcwPluginManager::instance()->registerPlugin(&creator), QStringLiteral("creator is registered"));
    check(SuProjectManager::instance()->initialize(workspaceName, &error),
          QStringLiteral("project manager initializes: %1").arg(error));

    QTemporaryDir temporary;
    const QString location = temporary.path() + QStringLiteral("/project");
    SuProject* project = creator.create(QStringLiteral("project"), location, &error);
    check(project != nullptr, QStringLiteral("project is created: %1").arg(error));
    if (!project)
    {
        return 1;
    }
    check(SuProjectManager::instance()->add(project).first, QStringLiteral("project is added"));

    SuProjectPreferences::registerPage(QStringLiteral("cpp/build/systems/demo"),
                                       [](SuProject*, QWidget* parent) -> QcwPreferencesPage*
    {
        return new TestPage { QStringLiteral("cpp/build/systems/demo"), QStringLiteral("Demo"), parent };
    });
    SuProjectPreferences::registerPage(QStringLiteral("cpp/build/systems/demo/steps"),
                                       [](SuProject*, QWidget* parent) -> QcwPreferencesPage*
    {
        return new TestPage { QStringLiteral("cpp/build/systems/demo/steps"), QStringLiteral("Steps"), parent };
    });
    // Outside the prefix: the dialog must not show it.
    SuProjectPreferences::registerPage(QStringLiteral("cpp/build/debugger"),
                                       [](SuProject*, QWidget* parent) -> QcwPreferencesPage*
    {
        return new TestPage { QStringLiteral("cpp/build/debugger"), QStringLiteral("Debugger"), parent };
    });

    {
        SuProjectSettingsDialog dialog { QStringLiteral("Build Settings — project"), project,
                                         QStringLiteral("cpp/build/systems/") };
        check(dialog.objectName() == QStringLiteral("projectSettingsDialog") &&
                  dialog.windowTitle() == QStringLiteral("Build Settings — project"),
              QStringLiteral("the dialog carries its title"));

        auto* tabs = dialog.findChild<QTabWidget*>(QStringLiteral("projectSettingsTabs"));
        check(tabs != nullptr, QStringLiteral("the dialog shows its pages as tabs"));
        if (tabs)
        {
            check(tabs->count() == 2, QStringLiteral("only pages below the prefix are shown"));
            QStringList titles;
            for (int index = 0; index < tabs->count(); ++index)
            {
                titles.append(tabs->tabText(index));
            }
            check(titles == QStringList { QStringLiteral("Demo"), QStringLiteral("Steps") },
                  QStringLiteral("the build-system pages are the tabs: %1").arg(titles.join(QLatin1Char(','))));
        }

        // The pages were loaded with the project provider, so their writes land in GusuProject.ini.
        if (tabs && tabs->count() == 2)
        {
            auto* demo = static_cast<TestPage*>(tabs->widget(0));
            auto* steps = static_cast<TestPage*>(tabs->widget(1));
            check(demo->loadCount == 1 && steps->loadCount == 1,
                  QStringLiteral("every shown page is loaded exactly once"));
        }
        const QSettings projectSettings { project->settingsFilePath(), QSettings::IniFormat };
        check(projectSettings.value(QStringLiteral("cpp/build/systems/demo/loaded")).toBool() &&
                  projectSettings.value(QStringLiteral("cpp/build/systems/demo/steps/loaded")).toBool(),
              QStringLiteral("page writes go to the project INI"));
        check(!projectSettings.value(QStringLiteral("cpp/build/debugger/loaded")).toBool(),
              QStringLiteral("a filtered-out page is not loaded"));
    }

    if (failures == 0)
    {
        QTextStream { stdout } << "passed\n";
    }
    return failures == 0 ? 0 : 1;
}
