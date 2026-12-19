// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// The project Steps page: configuration selector, one tab per build action (configure, build,
// install, clean), the step list of the active tab, the details form, immediate persistence in
// GusuProject.ini and restore defaults.

#include "SuBuildStepsPage.h"
#include "SuProjectPreferences.h"
#include "SuProjectSettingsDialog.h"
#include "SuProject.h"
#include "SuProjectManager.h"
#include "SuServices.h"
#include "SuWorkspacePaths.h"
#include "TestProjectCreator.h"

#include <QApplication>
#include <QComboBox>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSettings>
#include <QHash>
#include <QTabWidget>
#include <QcwPreferencesPage.h>
#include <QTemporaryDir>
#include <QTextStream>
#include <QcwPluginManager.h>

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

/// Counts the reloads a page gets; the Build Settings dialog owns the pages it shows.
class CountingPage : public QcwPreferencesPage
{
public:
    explicit CountingPage(const QString& group, QWidget* parent = nullptr) :
        QcwPreferencesPage { parent }, mGroup { group }
    {
    }

    QString settingsGroup() const override
    {
        return mGroup;
    }
    QString name() const override
    {
        return mGroup;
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
        ++mLoads;
    }

    int loads() const
    {
        return mLoads;
    }

private:
    QString mGroup;
    int mLoads { 0 };
};

QJsonObject storedSteps(const QString& settingsPath, const QString& configurationId)
{
    const QSettings store { settingsPath, QSettings::IniFormat };
    return QJsonDocument::fromJson(
               store.value(QStringLiteral("build/configuration/%1/steps").arg(configurationId)).toString().toUtf8())
        .object();
}

QJsonArray stepList(const QJsonObject& steps, const QString& action)
{
    return steps.value(action).toArray();
}
} // namespace

int main(int argc, char** argv)
{
    QApplication app { argc, argv };
    QCoreApplication::setApplicationName(QStringLiteral("gusu-build-steps-page-test"));
    QCoreApplication::setOrganizationName(QStringLiteral("gusu"));
    QCoreApplication::setOrganizationDomain(QStringLiteral("gusu.dev"));

    const QString workspaceName = QStringLiteral("build-steps-page-%1").arg(QCoreApplication::applicationPid());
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

    const QString settingsPath = project->settingsFilePath();
    const auto provider = [settingsPath]()
    {
        return QSettings { settingsPath, QSettings::IniFormat };
    };

    // The first page: defaults, a custom build step, enable/disable and order. It is destroyed
    // before the next page edits the same project file, so a test never reads stale state.
    {
        SuBuildStepsPage page { QStringLiteral("cpp/build/systems/cmake/steps"), project };
        page.setSettingsProvider(provider);
        page.loadSettings();

        auto* configuration = page.findChild<QComboBox*>(QStringLiteral("buildStepsConfiguration"));
        auto* tabs = page.findChild<QTabWidget*>(QStringLiteral("buildStepsTabs"));
        auto* addCustom = page.findChild<QAction*>(QStringLiteral("buildStepsAddCustom"));
        auto* removeButton = page.findChild<QPushButton*>(QStringLiteral("buildStepsRemove"));
        auto* upButton = page.findChild<QPushButton*>(QStringLiteral("buildStepsUp"));
        auto* downButton = page.findChild<QPushButton*>(QStringLiteral("buildStepsDown"));
        auto* nameEdit = page.findChild<QLineEdit*>(QStringLiteral("buildStepName"));
        auto* commandEdit = page.findChild<QLineEdit*>(QStringLiteral("buildStepCommand"));
        auto* argumentsEdit = page.findChild<QLineEdit*>(QStringLiteral("buildStepArguments"));
        auto* workingEdit = page.findChild<QLineEdit*>(QStringLiteral("buildStepWorkingDirectory"));
        auto* environmentEdit = page.findChild<QPlainTextEdit*>(QStringLiteral("buildStepEnvironment"));
        auto* systemNote = page.findChild<QLabel*>(QStringLiteral("buildStepSystemNote"));

        auto* buildList = page.findChild<QListWidget*>(QStringLiteral("buildStepsList_build"));
        auto* configureList = page.findChild<QListWidget*>(QStringLiteral("buildStepsList_configure"));
        auto* installList = page.findChild<QListWidget*>(QStringLiteral("buildStepsList_install"));
        auto* cleanList = page.findChild<QListWidget*>(QStringLiteral("buildStepsList_clean"));

        check(configuration && tabs && addCustom && removeButton && upButton && downButton && nameEdit && commandEdit &&
                  argumentsEdit && workingEdit && environmentEdit && systemNote && buildList && configureList &&
                  installList && cleanList,
              QStringLiteral("the page renders its controls"));
        check(tabs->count() == 4 && tabs->tabText(0) == QStringLiteral("Configure") &&
                  tabs->tabText(1) == QStringLiteral("Build") && tabs->tabText(2) == QStringLiteral("Install") &&
                  tabs->tabText(3) == QStringLiteral("Clean"),
              QStringLiteral("one tab per build action, in flow order"));
        check(page.name() == QStringLiteral("Steps"), QStringLiteral("the page is labelled Steps"));
        auto* addButton = page.findChild<QPushButton*>(QStringLiteral("buildStepsAdd"));
        check(addButton != nullptr, QStringLiteral("Add Step is a plain push button like the other actions"));
        check(configuration->currentData().toString() == QStringLiteral("debug"),
              QStringLiteral("the active configuration is selected"));

        QList<QListWidget*> lists { configureList, buildList, installList, cleanList };
        bool allDefaults = true;
        for (QListWidget* list : lists)
        {
            allDefaults = allDefaults && list->count() == 1 && list->item(0)->checkState() == Qt::Checked;
        }
        check(allDefaults, QStringLiteral("every tab starts with one enabled System step"));
        check(!removeButton->isEnabled() && systemNote->isVisibleTo(&page) && !nameEdit->isVisibleTo(&page),
              QStringLiteral("the System step cannot be removed and shows its note instead of the form"));

        // A custom build step: add it, then fill the details form; every edit persists.
        tabs->setCurrentIndex(1);
        addCustom->trigger();
        check(buildList->count() == 2 && buildList->currentRow() == 1 && nameEdit->isVisibleTo(&page),
              QStringLiteral("Add Step appends a custom step to the current tab"));
        nameEdit->setText(QStringLiteral("Generate"));
        commandEdit->setText(QStringLiteral("/bin/sh"));
        argumentsEdit->setText(QStringLiteral("-c \"printf 'one two'\""));
        workingEdit->setText(QStringLiteral("/tmp/work"));
        environmentEdit->setPlainText(QStringLiteral("FOO=bar\nBAZ=1 2\n"));

        QJsonObject steps = storedSteps(settingsPath, QStringLiteral("debug"));
        check(stepList(steps, QStringLiteral("build")).size() == 2,
              QStringLiteral("the build list is stored in the project settings"));
        check(stepList(steps, QStringLiteral("configure")).size() == 1 &&
                  stepList(steps, QStringLiteral("install")).size() == 1 &&
                  stepList(steps, QStringLiteral("clean")).size() == 1,
              QStringLiteral("the other action lists keep their default step"));
        const QJsonObject command = stepList(steps, QStringLiteral("build")).at(1).toObject();
        check(command.value(QStringLiteral("name")).toString() == QStringLiteral("Generate") &&
                  command.value(QStringLiteral("program")).toString() == QStringLiteral("/bin/sh") &&
                  command.value(QStringLiteral("workingDirectory")).toString() == QStringLiteral("/tmp/work"),
              QStringLiteral("the command step is stored with its fields"));
        const QJsonArray arguments = command.value(QStringLiteral("arguments")).toArray();
        check(arguments.size() == 2 && arguments.at(1).toString() == QStringLiteral("printf 'one two'"),
              QStringLiteral("arguments round-trip through the quoted line"));
        const QJsonObject environment = command.value(QStringLiteral("environment")).toObject();
        check(environment.value(QStringLiteral("FOO")).toString() == QStringLiteral("bar") &&
                  environment.value(QStringLiteral("BAZ")).toString() == QStringLiteral("1 2"),
              QStringLiteral("KEY=VALUE environment lines are stored"));

        // Unchecking the System step persists the disabled state.
        buildList->item(0)->setCheckState(Qt::Unchecked);
        steps = storedSteps(settingsPath, QStringLiteral("debug"));
        check(!stepList(steps, QStringLiteral("build")).at(0).toObject().value(QStringLiteral("enabled")).toBool(true),
              QStringLiteral("unchecking a step persists its disabled state"));

        // Moving the custom step above the System step persists the new order.
        buildList->setCurrentRow(1);
        upButton->click();
        steps = storedSteps(settingsPath, QStringLiteral("debug"));
        check(stepList(steps, QStringLiteral("build")).at(0).toObject().value(QStringLiteral("kind")).toString() ==
                  QStringLiteral("command"),
              QStringLiteral("Move Up changes the stored order"));

        // The Configure tab has its own list; adding there leaves Build alone.
        tabs->setCurrentIndex(0);
        addCustom->trigger();
        nameEdit->setText(QStringLiteral("Prepare"));
        commandEdit->setText(QStringLiteral("/bin/true"));
        steps = storedSteps(settingsPath, QStringLiteral("debug"));
        check(stepList(steps, QStringLiteral("configure")).size() == 2 &&
                  stepList(steps, QStringLiteral("build")).size() == 2,
              QStringLiteral("Configure steps are stored separately from Build steps"));
        check(stepList(steps, QStringLiteral("configure")).at(1).toObject().value(QStringLiteral("name")).toString() ==
                  QStringLiteral("Prepare"),
              QStringLiteral("the Configure step keeps its name"));
    }

    // A fresh page (the next time the dialog opens) sees the stored lists.
    {
        SuBuildStepsPage reloaded { QStringLiteral("cpp/build/systems/cmake/steps"), project };
        reloaded.setSettingsProvider(provider);
        reloaded.loadSettings();
        auto* tabs = reloaded.findChild<QTabWidget*>(QStringLiteral("buildStepsTabs"));
        auto* buildList = reloaded.findChild<QListWidget*>(QStringLiteral("buildStepsList_build"));
        auto* configureList = reloaded.findChild<QListWidget*>(QStringLiteral("buildStepsList_configure"));
        check(buildList && buildList->count() == 2 && buildList->item(0)->text().startsWith(QStringLiteral("Generate")),
              QStringLiteral("a reloaded page shows the moved build step first"));
        check(configureList && configureList->count() == 2 &&
                  configureList->item(1)->text().startsWith(QStringLiteral("Prepare")),
              QStringLiteral("a reloaded page restores the Configure step"));

        // Remove the custom steps from both tabs.
        auto* removeButton = reloaded.findChild<QPushButton*>(QStringLiteral("buildStepsRemove"));
        tabs->setCurrentIndex(1);
        buildList->setCurrentRow(0);
        check(removeButton && removeButton->isEnabled(), QStringLiteral("a custom step can be removed"));
        removeButton->click();
        tabs->setCurrentIndex(0);
        configureList->setCurrentRow(1);
        removeButton->click();
        QJsonObject steps = storedSteps(settingsPath, QStringLiteral("debug"));
        check(stepList(steps, QStringLiteral("build")).size() == 1 &&
                  stepList(steps, QStringLiteral("configure")).size() == 1,
              QStringLiteral("removing the custom steps leaves the System steps"));

        reloaded.restoreDefaults();
        steps = storedSteps(settingsPath, QStringLiteral("debug"));
        bool restored = true;
        for (const QString& action : { QStringLiteral("configure"), QStringLiteral("build"), QStringLiteral("install"),
                                       QStringLiteral("clean") })
        {
            restored = restored && stepList(steps, action).size() == 1 &&
                       stepList(steps, action).at(0).toObject().value(QStringLiteral("kind")).toString() ==
                           QStringLiteral("system") &&
                       stepList(steps, action).at(0).toObject().value(QStringLiteral("enabled")).toBool(true);
        }
        check(restored, QStringLiteral("Restore Defaults resets all four lists"));

        // A malformed environment line is reported and not stored.
        tabs->setCurrentIndex(1);
        auto* reloadedAdd = reloaded.findChild<QAction*>(QStringLiteral("buildStepsAddCustom"));
        auto* reloadedEnvironment = reloaded.findChild<QPlainTextEdit*>(QStringLiteral("buildStepEnvironment"));
        auto* reloadedError = reloaded.findChild<QLabel*>(QStringLiteral("buildStepEnvironmentError"));
        reloadedAdd->trigger();
        reloadedEnvironment->setPlainText(QStringLiteral("not an assignment"));
        check(reloadedError && !reloadedError->text().isEmpty(),
              QStringLiteral("an invalid environment line is reported"));
        steps = storedSteps(settingsPath, QStringLiteral("debug"));
        check(stepList(steps, QStringLiteral("build")).size() == 2 && stepList(steps, QStringLiteral("build"))
                                                                          .at(1)
                                                                          .toObject()
                                                                          .value(QStringLiteral("environment"))
                                                                          .toObject()
                                                                          .isEmpty(),
              QStringLiteral("an invalid environment line is not stored"));
        reloadedEnvironment->setPlainText(QStringLiteral("OK=1"));
        check(reloadedError && reloadedError->text().isEmpty(),
              QStringLiteral("a valid environment line clears the error"));
    }

    // Switching the configuration writes the active id and keeps the two lists apart.
    {
        project->setSettingValue(QStringLiteral("build/activeConfiguration"), QStringLiteral("release"));
        SuBuildStepsPage releasePage { QStringLiteral("cpp/build/systems/cmake/steps"), project };
        releasePage.setSettingsProvider(provider);
        releasePage.loadSettings();
        auto* releaseConfiguration = releasePage.findChild<QComboBox*>(QStringLiteral("buildStepsConfiguration"));
        auto* releaseList = releasePage.findChild<QListWidget*>(QStringLiteral("buildStepsList_build"));
        check(releaseConfiguration && releaseConfiguration->currentData().toString() == QStringLiteral("release"),
              QStringLiteral("the stored active configuration is selected"));
        check(releaseList && releaseList->count() == 1,
              QStringLiteral("the Release configuration keeps its own default step list"));
        auto* releaseTabs = releasePage.findChild<QTabWidget*>(QStringLiteral("buildStepsTabs"));
        auto* releaseAdd = releasePage.findChild<QAction*>(QStringLiteral("buildStepsAddCustom"));
        releaseTabs->setCurrentIndex(1);
        releaseAdd->trigger();
        const QJsonObject releaseSteps = storedSteps(settingsPath, QStringLiteral("release"));
        check(stepList(releaseSteps, QStringLiteral("build")).size() == 2 &&
                  stepList(storedSteps(settingsPath, QStringLiteral("debug")), QStringLiteral("build")).size() == 2,
              QStringLiteral("the Release edit does not overwrite the Debug list"));
    }

    // --- The Build Settings dialog reloads a page when it becomes visible ----------------
    // The Steps page derives its System command preview from the build options another page
    // edits, so the dialog has to ask a page for its content again on every switch; loading it
    // once at construction left the old preview on screen (IDE-014).
    {
        QHash<QString, CountingPage*> created;
        const auto registerPage = [&created](const QString& group)
        {
            SuProjectPreferences::registerPage(group, [&created, group](SuProject*, QWidget* parent)
            {
                auto* page = new CountingPage { group, parent };
                created.insert(group, page);
                return page;
            });
        };
        registerPage(QStringLiteral("cpp/build/systems/test-first"));
        registerPage(QStringLiteral("cpp/build/systems/test-second"));

        SuProjectSettingsDialog dialog { QStringLiteral("Build Settings"), project,
                                         QStringLiteral("cpp/build/systems/") };
        auto* tabs = dialog.findChild<QTabWidget*>(QStringLiteral("projectSettingsTabs"));
        check(tabs && tabs->count() == 2, QStringLiteral("the dialog shows the pages under its prefix"));
        check(created.size() == 2, QStringLiteral("the dialog creates one page per registered group"));
        CountingPage* first = created.value(QStringLiteral("cpp/build/systems/test-first"));
        CountingPage* second = created.value(QStringLiteral("cpp/build/systems/test-second"));
        if (tabs && first && second)
        {
            check(tabs->widget(0) == first && tabs->widget(1) == second,
                  QStringLiteral("the dialog shows the pages in group order"));
            {
                check(first->loads() == 1 && second->loads() == 1,
                      QStringLiteral("each page is loaded once when the dialog is built"));

                tabs->setCurrentIndex(1);
                check(second->loads() == 2, QStringLiteral("showing a page reloads it"));
                check(first->loads() == 1, QStringLiteral("the page left behind is not reloaded"));

                tabs->setCurrentIndex(0);
                check(first->loads() == 2, QStringLiteral("coming back reloads the page again"));
            }
        }
    }

    SuServices::shutdown();
    if (failures == 0)
    {
        QTextStream { stdout } << "passed\n";
    }
    return failures == 0 ? 0 : 1;
}
