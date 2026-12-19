// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// Descriptor-driven build-system pages: tool discovery, the CMake page's fields (including
// parallel jobs and extra build arguments), workspace/project inheritance and the project
// Properties factory.

#include "SuCompilerEntry.h"
#include "SuCompilerStore.h"
#include "SuBuildSettings.h"
#include "SuBuildSettingsPage.h"
#include "SuProject.h"
#include "SuProjectManager.h"
#include "SuProjectPreferences.h"
#include "SuToolDiscovery.h"
#include "FakeBuildSystem.h"
#include "SuWorkspacePaths.h"
#include "TestProjectCreator.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QFile>
#include <QFileInfo>
#include <QFormLayout>
#include <QGroupBox>
#include <QLineEdit>
#include <QSettings>
#include <QSpinBox>
#include <QTemporaryDir>
#include <QTextStream>
#include <QcwPluginManager.h>
#include <QcwSettings.h>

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

SuBuildToolSpec cmakeToolSpec()
{
    SuBuildToolSpec spec;
    spec.id = QStringLiteral("cmake");
    spec.label = QStringLiteral("CMake executable:");
    spec.executableNames = { QStringLiteral("cmake") };
    spec.environmentVariable = QStringLiteral("CMAKE");
    return spec;
}

SuBuildSettingsPage::Descriptor cmakePageDescriptor()
{
    SuBuildSettingsPage::Descriptor descriptor;
    descriptor.group = QStringLiteral("cpp/build/systems/cmake");
    descriptor.title = QStringLiteral("CMake");
    descriptor.namespaceId = QStringLiteral("cmake");
    descriptor.tools = { cmakeToolSpec() };

    SuBuildSettingField parallelJobs;
    parallelJobs.key = QStringLiteral("parallelJobs");
    parallelJobs.label = QStringLiteral("Parallel jobs:");
    parallelJobs.kind = SuBuildSettingKind::Integer;
    parallelJobs.defaultValue = 0;

    SuBuildSettingField buildArguments;
    buildArguments.key = QStringLiteral("buildArguments");
    buildArguments.label = QStringLiteral("Extra build arguments:");
    buildArguments.kind = SuBuildSettingKind::StringList;

    SuBuildSettingField generator;
    generator.key = QStringLiteral("generator");
    generator.label = QStringLiteral("Generator:");
    generator.kind = SuBuildSettingKind::Choice;
    generator.choices = { QString {}, QStringLiteral("Ninja"), QStringLiteral("Unix Makefiles") };
    generator.editable = true;

    SuBuildSettingField exportCompileCommands;
    exportCompileCommands.key = QStringLiteral("exportCompileCommands");
    exportCompileCommands.label = QStringLiteral("Export compile_commands.json");
    exportCompileCommands.kind = SuBuildSettingKind::Boolean;
    exportCompileCommands.defaultValue = true;

    SuBuildSettingField configureArguments;
    configureArguments.key = QStringLiteral("configureArguments");
    configureArguments.label = QStringLiteral("Extra configure arguments:");
    configureArguments.kind = SuBuildSettingKind::StringList;

    descriptor.options = { parallelJobs, buildArguments, generator, exportCompileCommands, configureArguments };
    return descriptor;
}
} // namespace

int main(int argc, char** argv)
{
    QApplication app { argc, argv };
    QCoreApplication::setApplicationName(QStringLiteral("gusu-build-preferences-test"));
    QCoreApplication::setOrganizationName(QStringLiteral("gusu"));

    {
        QSettings settings;
        settings.remove(QStringLiteral("gusu/build"));
        settings.remove(QStringLiteral("gusu/tools"));
        settings.remove(QStringLiteral("gusu/toolchain"));
        settings.sync();
    }

    // --- Tool discovery spec -------------------------------------------------------------
    QTemporaryDir toolDirectory;
    const QString scriptPath = toolDirectory.path() + QStringLiteral("/cmake");
    {
        QFile script { scriptPath };
        check(script.open(QIODevice::WriteOnly | QIODevice::Truncate),
              QStringLiteral("the fake cmake script is created"));
        script.write("#!/bin/sh\necho 'cmake version 9.9.9'\n");
        script.close();
        script.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner | QFile::ReadGroup |
                              QFile::ReadOther);
    }
#ifndef Q_OS_WIN
    const QByteArray oldPath = qgetenv("PATH");
    qputenv("PATH", toolDirectory.path().toLocal8Bit() + ':' + oldPath);
    const QList<SuToolCandidate> candidates = SuToolDiscovery::discover(cmakeToolSpec());
    check(!candidates.isEmpty() && QFileInfo { candidates.first().path }.fileName() == QStringLiteral("cmake"),
          QStringLiteral("discovery follows the plugin tool spec"));
    const SuToolCandidate probed = SuToolDiscovery::probe(scriptPath, cmakeToolSpec());
    check(probed.version.contains(QStringLiteral("9.9.9")), QStringLiteral("detect probes the tool version"));
    qputenv("PATH", oldPath);

    // A rustup shim must stay a shim: /usr/bin/cargo is a symlink to rustup and dispatches on
    // argv[0], so discovery must not canonicalize it to /usr/bin/rustup.
    QTemporaryDir symlinkDirectory;
    const QString realTool = symlinkDirectory.path() + QStringLiteral("/real-cargo");
    const QString shim = symlinkDirectory.path() + QStringLiteral("/cargo");
    {
        QFile file { realTool };
        check(file.open(QIODevice::WriteOnly | QIODevice::Truncate), QStringLiteral("the shim target is created"));
        file.write("#!/bin/sh\nexit 0\n");
        file.close();
        file.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner | QFile::ReadGroup |
                            QFile::ReadOther);
        check(QFile::link(realTool, shim), QStringLiteral("the cargo shim symlink is created"));
        qputenv("PATH", symlinkDirectory.path().toLocal8Bit() + ':' + oldPath);
        SuBuildToolSpec cargoSpec;
        cargoSpec.id = QStringLiteral("cargo");
        cargoSpec.executableNames = { QStringLiteral("cargo") };
        const QList<SuToolCandidate> shimCandidates = SuToolDiscovery::discover(cargoSpec);
        check(!shimCandidates.isEmpty() &&
                  QFileInfo { shimCandidates.first().path }.absoluteFilePath() == QFileInfo { shim }.absoluteFilePath(),
              QStringLiteral("discovery preserves the rustup-style shim path"));
        qputenv("PATH", oldPath);
    }
#endif

    // --- CMake plugin page (workspace) ---------------------------------------------------
    SuBuildSettingsPage cmakePage { cmakePageDescriptor() };
    auto* cmakeTool = cmakePage.findChild<QLineEdit*>(QStringLiteral("buildTool_cmake"));
    auto* parallelJobs = cmakePage.findChild<QSpinBox*>(QStringLiteral("buildOption_build_cmake_parallelJobs"));
    auto* buildArguments = cmakePage.findChild<QLineEdit*>(QStringLiteral("buildOption_build_cmake_buildArguments"));
    auto* generator = cmakePage.findChild<QComboBox*>(QStringLiteral("buildOption_build_cmake_generator"));
    auto* exportCommands =
        cmakePage.findChild<QCheckBox*>(QStringLiteral("buildOption_build_cmake_exportCompileCommands"));
    auto* configureArguments =
        cmakePage.findChild<QLineEdit*>(QStringLiteral("buildOption_build_cmake_configureArguments"));
    auto* optionsGroup = cmakePage.findChild<QGroupBox*>(QStringLiteral("buildOptionsGroup"));
    auto* optionsForm = optionsGroup ? optionsGroup->findChild<QFormLayout*>() : nullptr;
    check(cmakeTool && parallelJobs && buildArguments && generator && exportCommands && configureArguments,
          QStringLiteral("the CMake page renders its tools and options"));
    check(optionsGroup && optionsForm && optionsGroup->title() == QStringLiteral("CMake Settings") &&
              optionsGroup->isAncestorOf(parallelJobs) && optionsGroup->isAncestorOf(exportCommands),
          QStringLiteral("the build options live in a titled group"));
    check(exportCommands && exportCommands->text() == QStringLiteral("Export compile_commands.json"),
          QStringLiteral("the compile_commands checkbox carries its label on the right"));
    if (optionsForm && exportCommands)
    {
        bool exportIsLast = false;
        for (int row = 0; row < optionsForm->rowCount(); ++row)
        {
            const QLayoutItem* item = optionsForm->itemAt(row, QFormLayout::FieldRole);
            if (item && item->widget() == exportCommands)
            {
                exportIsLast = row == optionsForm->rowCount() - 1;
            }
        }
        check(exportIsLast, QStringLiteral("Export compile_commands.json is the last option"));
    }
    if (cmakeTool && parallelJobs && buildArguments && generator && exportCommands && configureArguments)
    {
        check(parallelJobs->value() == SuBuildSettings::defaultParallelJobs() && buildArguments->text().isEmpty(),
              QStringLiteral("the CMake page starts on the build defaults"));

        cmakeTool->setText(QStringLiteral("/opt/tools/cmake"));
        parallelJobs->setValue(12);
        buildArguments->setText(QStringLiteral("-j8 --keep-going"));
        generator->setCurrentText(QStringLiteral("Ninja"));
        exportCommands->setChecked(false);
        configureArguments->setText(QStringLiteral("-DFOO=1"));
        const QSettings stored = QcwSettings::get();
        check(stored.value(QStringLiteral("gusu/tools/cmake")).toString() == QStringLiteral("/opt/tools/cmake"),
              QStringLiteral("the plugin tool path is written"));
        check(stored.value(QStringLiteral("gusu/build/cmake/parallelJobs")).toInt() == 12,
              QStringLiteral("parallel jobs are a build-system field"));
        check(stored.value(QStringLiteral("gusu/build/cmake/buildArguments")).toStringList() ==
                  QStringList { QStringLiteral("-j8"), QStringLiteral("--keep-going") },
              QStringLiteral("extra build arguments are a build-system field"));
        check(stored.value(QStringLiteral("gusu/build/cmake/generator")).toString() == QStringLiteral("Ninja"),
              QStringLiteral("the plugin option is written under its namespace"));
        check(!stored.value(QStringLiteral("gusu/build/cmake/exportCompileCommands")).toBool(),
              QStringLiteral("the plugin boolean is written"));
        check(stored.value(QStringLiteral("gusu/build/cmake/configureArguments")).toStringList() ==
                  QStringList { QStringLiteral("-DFOO=1") },
              QStringLiteral("the plugin StringList is written"));
    }
    cmakePage.restoreDefaults();
    check(QcwSettings::get().value(QStringLiteral("gusu/tools/cmake")).toString().isEmpty(),
          QStringLiteral("the plugin page Restore Defaults clears the tool"));
    check(QcwSettings::get().value(QStringLiteral("gusu/build/cmake/exportCompileCommands")).toBool(),
          QStringLiteral("the plugin page Restore Defaults restores the option default"));
    check(QcwSettings::get().value(QStringLiteral("gusu/build/cmake/parallelJobs")).toInt() ==
                  SuBuildSettings::defaultParallelJobs() &&
              QcwSettings::get().value(QStringLiteral("gusu/build/cmake/buildArguments")).toStringList().isEmpty(),
          QStringLiteral("the plugin page Restore Defaults resets the build fields"));

    // --- Tool chain list follows the store when the page loads ---------------------------
    // The Tool Chains page writes the machine-level compiler list when it loads (first visit
    // auto-detects, Re-detect rewrites). A build page built before that - the workspace page is
    // built at plugin start - used to keep its construction-time snapshot of the list, so the
    // detected compilers could not be selected without restarting the IDE.
    {
        SuBuildSettingsPage::Descriptor toolchainDescriptor;
        toolchainDescriptor.group = QStringLiteral("cpp/build/systems/cmake");
        toolchainDescriptor.title = QStringLiteral("CMake");
        toolchainDescriptor.namespaceId = QStringLiteral("cmake");

        SuBuildSettingField defaultToolchain;
        defaultToolchain.key = QStringLiteral("defaultToolchain");
        defaultToolchain.label = QStringLiteral("Default tool chain:");
        defaultToolchain.kind = SuBuildSettingKind::ToolchainChoice;
        defaultToolchain.toolchainProviderId = QStringLiteral("cpp");
        toolchainDescriptor.options = { defaultToolchain };

        SuCompilerStore::setEntries(QStringLiteral("cpp"), {});

        SuBuildSettingsPage toolchainPage { toolchainDescriptor };
        auto* toolchainCombo = toolchainPage.findChild<QComboBox*>(
            QStringLiteral("buildOption_build_cmake_defaultToolchain"));
        check(toolchainCombo && toolchainCombo->count() == 1,
              QStringLiteral("the tool chain combo starts with only the system default"));

        SuCompilerEntry gcc;
        gcc.id = QStringLiteral("auto/gcc/usr/bin/gcc");
        gcc.name = QStringLiteral("GCC 13");
        gcc.type = QStringLiteral("GCC");
        gcc.cCompiler = QStringLiteral("/usr/bin/gcc");
        gcc.cxxCompiler = QStringLiteral("/usr/bin/g++");
        gcc.source = QStringLiteral("auto");
        SuCompilerEntry clang = gcc;
        clang.id = QStringLiteral("auto/clang/usr/bin/clang");
        clang.name = QStringLiteral("Clang 19");
        clang.type = QStringLiteral("Clang");
        clang.cCompiler = QStringLiteral("/usr/bin/clang");
        clang.cxxCompiler = QStringLiteral("/usr/bin/clang++");
        SuCompilerStore::setEntries(QStringLiteral("cpp"), { gcc, clang });

        // The preferences dialog calls loadSettings() when a page becomes visible.
        toolchainPage.loadSettings();
        check(toolchainCombo && toolchainCombo->count() == 3 &&
                  toolchainCombo->findData(gcc.id) >= 0 && toolchainCombo->findData(clang.id) >= 0,
              QStringLiteral("a compiler detected after the page was built becomes selectable"));
        check(toolchainCombo && toolchainCombo->findText(QStringLiteral("GCC 13")) >= 0,
              QStringLiteral("the combo shows the name the Tool Chains page lists"));

        // A stored id whose entry is gone still shows instead of silently selecting the first
        // compiler or the system default.
        QcwSettings::get().setValue(QStringLiteral("gusu/build/cmake/defaultToolchain"),
                                    QStringLiteral("manual/gone"));
        toolchainPage.loadSettings();
        check(toolchainCombo && toolchainCombo->currentData().toString() == QStringLiteral("manual/gone"),
              QStringLiteral("a stored tool chain id that no longer exists is still shown"));
        QcwSettings::get().remove(QStringLiteral("gusu/build/cmake/defaultToolchain"));
        SuCompilerStore::setEntries(QStringLiteral("cpp"), {});
    }

    // --- Project scope -------------------------------------------------------------------
    const QString workspaceName =
        QStringLiteral("gusu-build-preferences-project-%1").arg(QCoreApplication::applicationPid());
    QString error;
    check(SuWorkspacePaths::ensure(workspaceName, &error),
          QStringLiteral("the project preferences workspace is created: %1").arg(error));
    TestProjectCreator creator;
    FakeBuildSystem buildSystem;
    check(QcwPluginManager::instance()->registerPlugin(&creator),
          QStringLiteral("the test project creator is registered"));
    check(QcwPluginManager::instance()->registerPlugin(&buildSystem),
          QStringLiteral("the test build system is registered"));
    check(SuProjectManager::instance()->initialize(workspaceName, &error),
          QStringLiteral("the project manager initializes: %1").arg(error));

    QTemporaryDir projectDirectory;
    SuProject* project = creator.create(QStringLiteral("prefs-project"),
                                        projectDirectory.path() + QStringLiteral("/prefs-project"), &error);
    check(project != nullptr, QStringLiteral("the project is created: %1").arg(error));
    if (project)
    {
        check(SuProjectManager::instance()->add(project).first, QStringLiteral("the project is added"));
        const QString settingsPath = project->settingsFilePath();

        {
            QSettings workspaceSettings;
            workspaceSettings.setValue(QStringLiteral("gusu/build/cmake/parallelJobs"), 9);
            workspaceSettings.setValue(QStringLiteral("gusu/build/cmake/buildArguments"),
                                       QStringList { QStringLiteral("-j9") });
            workspaceSettings.setValue(QStringLiteral("gusu/build/cmake/generator"), QStringLiteral("Ninja"));
            workspaceSettings.setValue(QStringLiteral("gusu/tools/cmake"), QStringLiteral("/opt/ws/cmake"));
            workspaceSettings.sync();
        }

        SuBuildSettingsPage cmakeProjectPage { cmakePageDescriptor(), project };
        cmakeProjectPage.setSettingsProvider([settingsPath]()
        {
            return QSettings { settingsPath, QSettings::IniFormat };
        });
        cmakeProjectPage.loadSettings();

        auto* sectionOverride = cmakeProjectPage.findChild<QCheckBox*>(QStringLiteral("buildSectionOverride"));
        auto* projectTool = cmakeProjectPage.findChild<QLineEdit*>(QStringLiteral("buildTool_cmake"));
        auto* projectJobs = cmakeProjectPage.findChild<QSpinBox*>(QStringLiteral("buildOption_build_cmake_parallelJobs"));
        auto* projectArguments =
            cmakeProjectPage.findChild<QLineEdit*>(QStringLiteral("buildOption_build_cmake_buildArguments"));
        auto* projectGenerator =
            cmakeProjectPage.findChild<QComboBox*>(QStringLiteral("buildOption_build_cmake_generator"));
        check(sectionOverride && projectTool && projectJobs && projectArguments && projectGenerator,
              QStringLiteral("the plugin project page has its section controls"));
        if (sectionOverride && projectTool && projectJobs && projectArguments && projectGenerator)
        {
            check(!sectionOverride->isChecked() && !projectTool->isEnabled() &&
                      projectTool->text() == QStringLiteral("/opt/ws/cmake") && projectJobs->value() == 9 &&
                      projectArguments->text() == QStringLiteral("-j9") &&
                      projectGenerator->currentText() == QStringLiteral("Ninja"),
                  QStringLiteral("the plugin project page inherits workspace values"));

            sectionOverride->setChecked(true);
            projectTool->setText(QStringLiteral("/opt/project/cmake"));
            projectJobs->setValue(4);
            projectArguments->setText(QStringLiteral("-j4"));
            projectGenerator->setCurrentText(QStringLiteral("Unix Makefiles"));
            {
                const QSettings projectSettings { settingsPath, QSettings::IniFormat };
                check(projectSettings.value(QStringLiteral("tools/cmake")).toString() ==
                              QStringLiteral("/opt/project/cmake") &&
                          projectSettings.value(QStringLiteral("build/cmake/parallelJobs")).toInt() == 4 &&
                          projectSettings.value(QStringLiteral("build/cmake/buildArguments")).toStringList() ==
                              QStringList { QStringLiteral("-j4") } &&
                          projectSettings.value(QStringLiteral("build/cmake/generator")).toString() ==
                              QStringLiteral("Unix Makefiles"),
                      QStringLiteral("the plugin project overrides are written"));
            }

            sectionOverride->setChecked(false);
            {
                const QSettings projectSettings { settingsPath, QSettings::IniFormat };
                check(!projectSettings.contains(QStringLiteral("tools/cmake")) &&
                          !projectSettings.contains(QStringLiteral("build/cmake/parallelJobs")) &&
                          !projectSettings.contains(QStringLiteral("build/cmake/buildArguments")) &&
                          !projectSettings.contains(QStringLiteral("build/cmake/generator")),
                      QStringLiteral("unchecking removes the plugin project overrides"));
            }
        }

        // The project view only asks the factory registry; it never names a page class.
        SuProjectPreferences::registerPage(QStringLiteral("cpp/build/systems/cmake"),
                                           [](SuProject* pageProject, QWidget* parent) -> QcwPreferencesPage*
        {
            Q_UNUSED(parent)
            return new SuBuildSettingsPage { cmakePageDescriptor(), pageProject };
        });
        check(SuProjectPreferences::hasPages(), QStringLiteral("the build-system page factory is registered"));
        QMap<QString, QcwPreferencesPage*> pages = SuProjectPreferences::createPages(project);
        check(pages.contains(QStringLiteral("cpp/build/systems/cmake")) &&
                  pages.value(QStringLiteral("cpp/build/systems/cmake")) != nullptr,
              QStringLiteral("the factory creates the CMake project page"));
        qDeleteAll(pages);

        SuProjectPreferences::showFor(project, nullptr);
        QCoreApplication::processEvents();
        QWidget* projectDialog = nullptr;
        for (QWidget* widget : QApplication::topLevelWidgets())
        {
            if (widget->windowTitle().contains(QStringLiteral("Project Properties")))
            {
                projectDialog = widget;
            }
        }
        check(projectDialog != nullptr, QStringLiteral("the project Properties dialog opens"));
        if (projectDialog)
        {
            projectDialog->close();
            QCoreApplication::processEvents();
            QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        }

        SuProjectManager::instance()->remove(QStringLiteral("prefs-project"), false);
    }

    {
        QSettings workspaceSettings;
        workspaceSettings.remove(QStringLiteral("gusu/build"));
        workspaceSettings.remove(QStringLiteral("gusu/tools"));
        workspaceSettings.remove(QStringLiteral("gusu/toolchain"));
        workspaceSettings.sync();
    }

    return failures == 0 ? 0 : 1;
}
