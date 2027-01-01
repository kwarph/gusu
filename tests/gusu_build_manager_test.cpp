// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// Build manager integration: request resolution, adapter execution, parsing and results.

#include "FakeBuildSystem.h"
#include "SuBuildServiceImpl.h"
#include "SuBuildSettings.h"
#include "SuCompilerEntry.h"
#include "SuCompilerStore.h"
#include "SuEditor.h"
#include "SuEditorService.h"
#include "SuProjectManager.h"
#include "SuServices.h"
#include "SuWorkspacePaths.h"
#include "TestProjectCreator.h"

#include <QApplication>
#include <QDir>
#include <QEventLoop>
#include <QFileInfo>
#include <QSettings>
#include <QTemporaryDir>
#include <QTextStream>
#include <QTimer>
#include <QcwPluginManager.h>

#include <memory>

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

/// The minimum editor the build service needs to save a project's dirty buffers.
class TestEditor : public SuEditor
{
public:
    explicit TestEditor(const QString& path) :
        mPath { path }
    {
    }

    void openPath(const QString& path) override
    {
        mPath = path;
    }

    QString filePath() const override
    {
        return mPath;
    }

    bool saveDocument(QString* error) override
    {
        ++saveCount;
        if (failSave)
        {
            if (error)
            {
                *error = QStringLiteral("disk is read-only");
            }
            return false;
        }
        mModified = false;
        return true;
    }

    bool isModified() const override
    {
        return mModified;
    }

    QString text() const override
    {
        return {};
    }

    void revealPosition(int, bool) override
    {
    }

    void revealRange(int, int) override
    {
    }

    int positionAt(int, int) const override
    {
        return 0;
    }

    void refreshTitle() override
    {
    }

    void fileMoved(const QString& path) override
    {
        mPath = path;
    }

    bool mModified { true };
    bool failSave { false };
    int saveCount { 0 };

private:
    QString mPath;
};

} // namespace

int main(int argc, char** argv)
{
    QApplication app { argc, argv };
    QCoreApplication::setApplicationName(QStringLiteral("gusu-build-manager-test"));
    QCoreApplication::setOrganizationName(QStringLiteral("gusu"));
    QCoreApplication::setOrganizationDomain(QStringLiteral("gusu.dev"));

    const QString workspaceName = QStringLiteral("build-manager-test-%1").arg(QCoreApplication::applicationPid());
    QString error;
    check(SuWorkspacePaths::ensure(workspaceName, &error), QStringLiteral("workspace is created: %1").arg(error));

    TestProjectCreator creator;
    FakeBuildSystem buildSystem;
    check(QcwPluginManager::instance()->registerPlugin(&creator), QStringLiteral("creator is registered"));
    check(QcwPluginManager::instance()->registerPlugin(&buildSystem), QStringLiteral("build system is registered"));
    check(SuProjectManager::instance()->initialize(workspaceName, &error),
          QStringLiteral("project manager initializes: %1").arg(error));

    QTemporaryDir temporary;
    const QString location = QDir { temporary.path() }.filePath(QStringLiteral("project"));
    SuProject* project = creator.create(QStringLiteral("project"), location, &error);
    check(project != nullptr, QStringLiteral("project is created: %1").arg(error));
    if (!project)
    {
        return 1;
    }
    check(SuProjectManager::instance()->add(project).first, QStringLiteral("project is added"));

    SuProject* otherProject = creator.create(
        QStringLiteral("other-project"), QDir { temporary.path() }.filePath(QStringLiteral("other-project")), &error);
    check(otherProject && SuProjectManager::instance()->add(otherProject).first,
          QStringLiteral("a second project is added: %1").arg(error));

    SuServices::add<SuEditorService>(std::make_unique<SuEditorService>());
    check(SuServices::startEager(&error), QStringLiteral("the editor service starts: %1").arg(error));
    auto* editorService = SuServices::get<SuEditorService>();
    check(editorService != nullptr, QStringLiteral("the editor service is reachable"));

    TestEditor editor { QDir { location }.filePath(QStringLiteral("main.cpp")) };
    if (editorService)
    {
        editorService->trackEditor(&editor);
    }

    SuBuildServiceImpl manager;
    check(manager.initialize(&error), QStringLiteral("manager initializes: %1").arg(error));

    const SuBuildRequest request = manager.requestForProject(QStringLiteral("project"), SuBuildAction::Build, &error);
    check(error.isEmpty(), QStringLiteral("request resolves: %1").arg(error));
    check(request.configuration.buildSystemId == QStringLiteral("testbuild"),
          QStringLiteral("request uses the creator's build-system id"));
    check(request.projectDirectory == QFileInfo { location }.absoluteFilePath(),
          QStringLiteral("request carries the project directory"));
    check(request.configuration.parallelJobs == SuBuildSettings::defaultParallelJobs(),
          QStringLiteral("parallel jobs start on the default"));
    check(request.configuration.buildDirectory == QDir { location }.filePath(QStringLiteral("build/debug")),
          QStringLiteral("without an override the core build-directory default is used"));

    // A source-tree adapter (plain Make) can replace the default without project settings.
    buildSystem.defaultBuildDirectoryOverride = QFileInfo { location }.absoluteFilePath();
    const SuBuildRequest sourceTree =
        manager.requestForProject(QStringLiteral("project"), QStringLiteral("debug"), SuBuildAction::Build, &error);
    check(error.isEmpty() && sourceTree.configuration.buildDirectory == QFileInfo { location }.absoluteFilePath(),
          QStringLiteral("the adapter default build directory is honored"));
    buildSystem.defaultBuildDirectoryOverride.clear();

    // Parallel jobs and extra build arguments are build-system options now: workspace
    // default -> project override, most specific wins.
    {
        QSettings workspaceSettings;
        workspaceSettings.setValue(QStringLiteral("gusu/build/testbuild/parallelJobs"), 7);
        workspaceSettings.setValue(QStringLiteral("gusu/build/testbuild/buildArguments"),
                                   QStringList { QStringLiteral("-j7") });
        workspaceSettings.sync();
    }
    SuBuildRequest workspaceRequest =
        manager.requestForProject(QStringLiteral("project"), SuBuildAction::Build, &error);
    check(workspaceRequest.configuration.parallelJobs == 7,
          QStringLiteral("the workspace parallel default reaches the build request"));
    check(workspaceRequest.configuration.buildArguments == QStringList { QStringLiteral("-j7") },
          QStringLiteral("the workspace build arguments reach the build request"));

    check(project->setSettingValue(QStringLiteral("build/testbuild/parallelJobs"), 5),
          QStringLiteral("the project override is written"));
    SuBuildRequest projectRequest = manager.requestForProject(QStringLiteral("project"), SuBuildAction::Build, &error);
    check(projectRequest.configuration.parallelJobs == 5,
          QStringLiteral("the project override wins over the workspace default"));

    {
        QSettings workspaceSettings;
        workspaceSettings.setValue(QStringLiteral("gusu/tools/cmake"), QStringLiteral("/opt/ws/cmake"));
        workspaceSettings.sync();
    }
    SuBuildRequest toolRequest = manager.requestForProject(QStringLiteral("project"), SuBuildAction::Build, &error);
    check(toolRequest.tools.value(QStringLiteral("cmake")) == QStringLiteral("/opt/ws/cmake"),
          QStringLiteral("the workspace CMake path reaches the request"));
    check(project->setSettingValue(QStringLiteral("tools/cmake"), QStringLiteral("/opt/project/cmake")),
          QStringLiteral("the project tool override is written"));
    SuBuildRequest projectToolRequest =
        manager.requestForProject(QStringLiteral("project"), SuBuildAction::Build, &error);
    check(projectToolRequest.tools.value(QStringLiteral("cmake")) == QStringLiteral("/opt/project/cmake"),
          QStringLiteral("the project CMake path wins over the workspace"));
    // The selected compiler tool chain overrides the provider's tools and legacy options.
    {
        SuCompilerEntry entry;
        entry.id = QStringLiteral("auto/gcc/test");
        entry.name = QStringLiteral("GCC test");
        entry.type = QStringLiteral("GCC");
        entry.cCompiler = QStringLiteral("/opt/fake/gcc");
        entry.cxxCompiler = QStringLiteral("/opt/fake/g++");
        entry.toolchainFile = QStringLiteral("/opt/fake/toolchain.cmake");
        entry.sysroot = QStringLiteral("/opt/fake/sysroot");
        entry.targetTriple = QStringLiteral("aarch64-linux-gnu");
        entry.source = QStringLiteral("auto");
        SuCompilerStore::setEntries(QStringLiteral("cpp"), { entry });

        QSettings workspaceSettings;
        workspaceSettings.setValue(QStringLiteral("gusu/build/testbuild/defaultToolchain"), entry.id);
        workspaceSettings.sync();

        SuBuildRequest entryRequest =
            manager.requestForProject(QStringLiteral("project"), SuBuildAction::Build, &error);
        check(entryRequest.tools.value(QStringLiteral("cc")) == entry.cCompiler &&
                  entryRequest.tools.value(QStringLiteral("c++")) == entry.cxxCompiler,
              QStringLiteral("the selected tool chain supplies the compilers"));
        check(entryRequest.toolchainOptions.value(QStringLiteral("toolchainFile")) == entry.toolchainFile &&
                  entryRequest.toolchainOptions.value(QStringLiteral("sysroot")) == entry.sysroot &&
                  entryRequest.toolchainOptions.value(QStringLiteral("target")) == entry.targetTriple,
              QStringLiteral("the selected tool chain supplies the toolchain options"));

        workspaceSettings.remove(QStringLiteral("gusu/build/testbuild/defaultToolchain"));
        workspaceSettings.remove(QStringLiteral("gusu/toolchain/cpp/entries"));
        workspaceSettings.sync();
    }

    // A Rust entry is a rustup toolchain: it supplies rustc and RUSTUP_TOOLCHAIN instead of
    // the C/C++ compiler pair.
    {
        buildSystem.defaultToolchainId = QStringLiteral("rust");
        SuCompilerEntry entry;
        entry.id = QStringLiteral("auto/rustup/stable");
        entry.name = QStringLiteral("stable");
        entry.type = QStringLiteral("Rust");
        entry.cxxCompiler = QStringLiteral("/opt/fake/rustc");
        entry.toolchainName = QStringLiteral("stable-x86_64-unknown-linux-gnu");
        entry.targetTriple = QStringLiteral("x86_64-unknown-linux-gnu");
        entry.source = QStringLiteral("auto");
        SuCompilerStore::setEntries(QStringLiteral("rust"), { entry });

        QSettings workspaceSettings;
        workspaceSettings.setValue(QStringLiteral("gusu/build/testbuild/defaultToolchain"), entry.id);
        workspaceSettings.sync();

        SuBuildRequest rustRequest = manager.requestForProject(QStringLiteral("project"), SuBuildAction::Build, &error);
        check(rustRequest.tools.value(QStringLiteral("rustc")) == entry.cxxCompiler &&
                  rustRequest.toolchainOptions.value(QStringLiteral("toolchain")) == entry.toolchainName,
              QStringLiteral("the Rust tool chain supplies rustc and RUSTUP_TOOLCHAIN"));
        check(!rustRequest.tools.contains(QStringLiteral("c++")) &&
                  rustRequest.toolchainOptions.value(QStringLiteral("target")) == entry.targetTriple,
              QStringLiteral("a Rust tool chain does not fill the C/C++ compiler slots"));

        buildSystem.defaultToolchainId = QStringLiteral("cpp");
        workspaceSettings.remove(QStringLiteral("gusu/build/testbuild/defaultToolchain"));
        workspaceSettings.remove(QStringLiteral("gusu/toolchain/rust/entries"));
        workspaceSettings.sync();
    }

    project->removeSettingValue(QStringLiteral("build/testbuild/parallelJobs"));
    project->removeSettingValue(QStringLiteral("tools/cmake"));
    {
        QSettings workspaceSettings;
        workspaceSettings.remove(QStringLiteral("gusu/build/testbuild"));
        workspaceSettings.remove(QStringLiteral("gusu/tools/cmake"));
        workspaceSettings.sync();
    }

    int diagnostics = 0;
    SuBuildDiagnostic lastDiagnostic;
    QByteArray output;
    bool finished = false;
    SuBuildResult result;
    SuBuildState lastState = SuBuildState::Idle;
    QString lastErrorProject;
    QString lastErrorMessage;
    QObject::connect(&manager, &SuBuildService::errorOccurred, [&](const QString& projectName, const QString& message)
    {
        lastErrorProject = projectName;
        lastErrorMessage = message;
    });
    QObject::connect(&manager, &SuBuildService::diagnostic, [&](const SuBuildDiagnostic& diagnostic)
    {
        ++diagnostics;
        lastDiagnostic = diagnostic;
    });
    QObject::connect(&manager, &SuBuildService::output, [&](const SuBuildOutput& chunk)
    {
        output.append(chunk.text.toUtf8());
    });
    QObject::connect(&manager, &SuBuildService::stateChanged, [&](const QString&, const QString&, SuBuildState state)
    {
        lastState = state;
    });

    QEventLoop loop;
    QTimer::singleShot(5000, &loop, &QEventLoop::quit);
    QObject::connect(&manager, &SuBuildService::finished, [&](const SuBuildResult& value)
    {
        result = value;
        finished = true;
        loop.quit();
    });

    check(manager.build(request, &error), QStringLiteral("build starts: %1").arg(error));
    check(editor.saveCount == 1 && !editor.isModified(),
          QStringLiteral("a dirty project buffer is saved before the build starts"));
    loop.exec();

    check(finished, QStringLiteral("build finishes"));
    check(!result.success && result.exitCode == 1, QStringLiteral("failure result carries the exit code"));
    check(lastState == SuBuildState::Failed, QStringLiteral("failure state is published"));
    check(output.contains("raw out"), QStringLiteral("raw output reaches consumers"));
    check(diagnostics == 1, QStringLiteral("adapter parser produces one diagnostic"));
    if (diagnostics == 1)
    {
        check(lastDiagnostic.path == QDir { location }.filePath(QStringLiteral("main.cpp")),
              QStringLiteral("relative diagnostic path is resolved"));
        check(lastDiagnostic.line == 2 && lastDiagnostic.column == 3, QStringLiteral("diagnostic location is parsed"));
        check(lastDiagnostic.message == QStringLiteral("boom"), QStringLiteral("diagnostic message is parsed"));
        check(!result.buildId.isEmpty() && lastDiagnostic.buildId == result.buildId &&
                  lastDiagnostic.projectName == QStringLiteral("project"),
              QStringLiteral("diagnostic is attributed to the build"));
    }

    // The engine owns one active build process for the whole workspace. A second request is
    // rejected instead of replacing the active job, even when it targets another project.
    {
        buildSystem.slowBuildMs = 500;
        QEventLoop busyLoop;
        bool busyFinished = false;
        SuBuildResult busyResult;
        const auto busyConnection =
            QObject::connect(&manager, &SuBuildService::finished, &busyLoop, [&](const SuBuildResult& value)
        {
            if (value.projectName != QStringLiteral("other-project"))
            {
                return;
            }
            busyResult = value;
            busyFinished = true;
            busyLoop.quit();
        });
        SuBuildRequest otherRequest =
            manager.requestForProject(QStringLiteral("other-project"), SuBuildAction::Build, &error);
        check(error.isEmpty(), QStringLiteral("the other project resolves: %1").arg(error));
        error.clear();
        check(manager.build(otherRequest, &error), QStringLiteral("the other project's build starts: %1").arg(error));
        check(manager.stateForProject(QStringLiteral("other-project")) != SuBuildState::Idle,
              QStringLiteral("the other project's build is active"));

        const int savesBeforeReject = editor.saveCount;
        editor.mModified = true;
        error.clear();
        lastErrorProject.clear();
        lastErrorMessage.clear();
        check(!manager.build(request, &error),
              QStringLiteral("a build for another project is rejected while one is running"));
        check(error.contains(QStringLiteral("already running")),
              QStringLiteral("the rejection names the active build: %1").arg(error));
        check(lastErrorProject == QStringLiteral("project") && lastErrorMessage == error,
              QStringLiteral("the rejection reaches errorOccurred for the Build console"));
        check(manager.stateForProject(QStringLiteral("other-project")) != SuBuildState::Idle &&
                  manager.stateForProject(QStringLiteral("project")) == SuBuildState::Idle,
              QStringLiteral("the active build keeps running and the rejected project gets no job"));
        check(editor.saveCount == savesBeforeReject && editor.isModified(),
              QStringLiteral("a rejected request does not save the other project's buffers"));
        editor.mModified = false;

        busyLoop.exec();
        QObject::disconnect(busyConnection);
        check(busyFinished && busyResult.success && !busyResult.canceled,
              QStringLiteral("the active build finishes without being canceled"));
        buildSystem.slowBuildMs = 0;
    }

    // A project without a loaded adapter, and a required build tool missing from the request,
    // are preflight failures: build() returns false and publishes the same reason through
    // errorOccurred() so the Build console cannot stay silent. No job is created.
    {
        SuBuildRequest missingAdapter = request;
        missingAdapter.configuration.buildSystemId = QStringLiteral("meson");
        error.clear();
        lastErrorProject.clear();
        lastErrorMessage.clear();
        check(!manager.build(missingAdapter, &error), QStringLiteral("a project without an adapter is rejected"));
        check(error.contains(QStringLiteral("not loaded")),
              QStringLiteral("the missing adapter is named in the error"));
        check(lastErrorProject == QStringLiteral("project") && lastErrorMessage == error,
              QStringLiteral("the preflight failure reaches errorOccurred for the Build console"));
        check(manager.stateForProject(QStringLiteral("project")) == SuBuildState::Idle,
              QStringLiteral("a missing adapter leaves no build job behind"));
    }
    {
        buildSystem.requiredTool = true;
        SuBuildRequest missingTool = request;
        missingTool.tools.clear();
        error.clear();
        lastErrorMessage.clear();
        check(!manager.build(missingTool, &error), QStringLiteral("a missing required build tool is rejected"));
        check(error.contains(QStringLiteral("was not found")),
              QStringLiteral("the missing build tool is named in the error"));
        check(lastErrorMessage == error,
              QStringLiteral("the missing-tool failure reaches errorOccurred for the Build console"));
        buildSystem.requiredTool = false;
    }
    {
        buildSystem.validationError = QStringLiteral("the adapter rejected this request");
        error.clear();
        lastErrorMessage.clear();
        check(!manager.build(request, &error), QStringLiteral("adapter validation rejects the request"));
        check(error == buildSystem.validationError && lastErrorMessage == error,
              QStringLiteral("the adapter validation reason reaches the caller and errorOccurred"));
        check(manager.stateForProject(QStringLiteral("project")) == SuBuildState::Idle,
              QStringLiteral("a validation failure leaves no build job behind"));
        buildSystem.validationError.clear();
    }

    // A save failure aborts the build before any job starts, so the compiler never sees stale
    // or unreadable buffers.
    editor.mModified = true;
    editor.failSave = true;
    error.clear();
    check(!manager.build(request, &error), QStringLiteral("a failed save aborts the build"));
    check(error.contains(QStringLiteral("could not be saved")),
          QStringLiteral("the save failure is reported to the caller"));
    check(manager.stateForProject(QStringLiteral("project")) == SuBuildState::Idle,
          QStringLiteral("no build job is left behind after a failed save"));
    editor.failSave = false;

    // Configure reads CMakeLists.txt and the generator inputs, so it saves the project's dirty
    // buffers first as well, and it must not run the build command.
    editor.mModified = true;
    editor.saveCount = 0;
    finished = false;
    result = {};
    output.clear();
    error.clear();
    SuBuildRequest configureRequest = request;
    configureRequest.action = SuBuildAction::Configure;
    check(manager.build(configureRequest, &error), QStringLiteral("configure starts: %1").arg(error));
    check(editor.saveCount == 1 && !editor.isModified(),
          QStringLiteral("a dirty project buffer is saved before configure starts"));
    loop.exec();
    check(finished && result.success && lastState == SuBuildState::Succeeded,
          QStringLiteral("configure finishes successfully"));
    check(output.contains("configure ok") && !output.contains("raw out"),
          QStringLiteral("configure runs only the configure command"));

    // A configure command that exits successfully without producing a build tree must fail
    // instead of reporting success; a wrapper that launches the real tool in the background
    // produces exactly this exit-0/no-output shape.
    buildSystem.reportsConfigured = false;
    finished = false;
    result = {};
    output.clear();
    lastState = SuBuildState::Idle;
    check(manager.build(configureRequest, &error),
          QStringLiteral("a configure that produces no build tree starts: %1").arg(error));
    if (!finished)
    {
        loop.exec();
    }
    check(finished && !result.success && lastState == SuBuildState::Failed,
          QStringLiteral("a configure without a usable build tree fails"));
    check(result.message.contains(QStringLiteral("build directory is not usable")),
          QStringLiteral("the configure postcondition explains the failure"));
    check(output.contains("build directory is not usable"),
          QStringLiteral("the configure postcondition reaches the Build Console"));
    buildSystem.reportsConfigured = true;

    // Make/Cargo declare no configure step. The generic Configure command must finish
    // successfully with an explanation, not fail because its command list is empty.
    buildSystem.hasConfigureStep = false;
    finished = false;
    result = {};
    output.clear();
    error.clear();
    lastState = SuBuildState::Idle;
    SuBuildRequest noConfigureRequest = request;
    noConfigureRequest.action = SuBuildAction::Configure;
    check(manager.build(noConfigureRequest, &error), QStringLiteral("configure without a step starts: %1").arg(error));
    if (!finished)
    {
        // The no-op configure finishes synchronously; only wait when the signal has not fired.
        loop.exec();
    }
    check(finished && result.success && lastState == SuBuildState::Succeeded,
          QStringLiteral("configure without a step succeeds"));
    check(result.message.contains(QStringLiteral("Nothing to configure")) && output.contains("has no configure step"),
          QStringLiteral("the no-op configure explains itself"));
    buildSystem.hasConfigureStep = true;

    // A tool that creates its own build directory (Cargo writes CACHEDIR.TAG) opts out of the
    // service pre-creating it. Clean on a missing target directory must not create one first.
    {
        const QString ownedDirectory =
            QDir { QFileInfo { location }.absoluteFilePath() }.filePath(QStringLiteral("owned-target"));
        QDir { ownedDirectory }.removeRecursively();
        buildSystem.createsBuildDirectory = true;
        buildSystem.successLogPath = QDir { temporary.path() }.filePath(QStringLiteral("owned-phases.log"));
        finished = false;
        result = {};
        output.clear();
        error.clear();
        lastState = SuBuildState::Idle;

        SuBuildRequest ownedRequest = request;
        ownedRequest.action = SuBuildAction::Clean;
        ownedRequest.configuration.buildDirectory = ownedDirectory;
        check(manager.build(ownedRequest, &error),
              QStringLiteral("clean for a tool-owned build directory starts: %1").arg(error));
        if (!finished)
        {
            loop.exec();
        }
        check(finished && result.success && lastState == SuBuildState::Succeeded,
              QStringLiteral("clean for a tool-owned build directory succeeds"));
        check(!QFileInfo::exists(ownedDirectory),
              QStringLiteral("the build service leaves a tool-owned build directory to the tool"));

        buildSystem.createsBuildDirectory = false;
        buildSystem.successLogPath.clear();
    }

    SuProjectManager::instance()->remove(QStringLiteral("project"), false);
    QcwPluginManager::instance()->removePlugin(QStringLiteral("gusu.TestProject"));
    QcwPluginManager::instance()->removePlugin(QStringLiteral("gusu.TestBuildSystem"));
    QDir { temporary.path() }.removeRecursively();
    QDir { SuWorkspacePaths::pathFor(workspaceName) }.removeRecursively();

    if (failures == 0)
    {
        QTextStream { stdout } << "passed\n";
    }
    return failures == 0 ? 0 : 1;
}
