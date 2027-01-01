// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// Cargo adapter: command shape and, when cargo is installed, a real build of an empty project.

#include "SuBuildSettingsPage.h"
#include "SuCargoBuildSystem.h"
#include "TestTools.h"

#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTextStream>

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

bool writeFile(const QString& path, const QByteArray& bytes)
{
    QDir {}.mkpath(QFileInfo { path }.absolutePath());
    QFile file { path };
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
    {
        return false;
    }
    return file.write(bytes) == bytes.size();
}

QString canonicalPath(const QString& path)
{
    const QFileInfo info { path };
    const QString canonical = info.canonicalFilePath();
    return canonical.isEmpty() ? info.absoluteFilePath() : canonical;
}

QString argumentValue(const QStringList& arguments, const QString& name)
{
    const int index = arguments.indexOf(name);
    return index >= 0 && index + 1 < arguments.size() ? arguments.at(index + 1) : QString();
}
} // namespace

int main(int argc, char** argv)
{
    QApplication app { argc, argv };

    SuCargoBuildSystem adapter;
    check(adapter.buildSystemId() == QStringLiteral("cargo"), QStringLiteral("the adapter id is cargo"));
    check(adapter.artifactsAreAuthoritative(),
          QStringLiteral("Cargo's filtered artifact list is authoritative"));
    const SuBuildSystemDescriptor descriptor = adapter.descriptor();
    check(descriptor.tools.size() == 1 && descriptor.tools.first().id == QStringLiteral("cargo") &&
              descriptor.tools.first().required,
          QStringLiteral("the descriptor requires the cargo tool"));
    check(!descriptor.hasConfigureStep, QStringLiteral("Cargo has no configure step"));
    check(descriptor.defaultToolchainId == QStringLiteral("rust"),
          QStringLiteral("the Cargo descriptor uses the Rust tool chain provider"));
    bool hasDefaultToolchain = false;
    for (const SuBuildSettingField& field : descriptor.options)
    {
        hasDefaultToolchain = hasDefaultToolchain ||
                              (field.key == QStringLiteral("defaultToolchain") &&
                               field.kind == SuBuildSettingKind::ToolchainChoice &&
                               field.toolchainProviderId == QStringLiteral("rust"));
    }
    check(hasDefaultToolchain, QStringLiteral("the Cargo page has a Rust default tool chain field"));
    check(descriptor.toolchainPreview != nullptr, QStringLiteral("the Cargo page previews the selected tool chain"));
    if (descriptor.toolchainPreview)
    {
        SuCompilerEntry entry;
        entry.toolchainName = QStringLiteral("stable-x86_64-unknown-linux-gnu");
        entry.cxxCompiler = QStringLiteral("/opt/rustc");
        const QStringList preview = descriptor.toolchainPreview(entry);
        check(preview.contains(QStringLiteral("RUSTUP_TOOLCHAIN=stable-x86_64-unknown-linux-gnu")) &&
                  preview.contains(QStringLiteral("rustc: /opt/rustc")),
              QStringLiteral("the preview names RUSTUP_TOOLCHAIN and rustc"));
    }

    {
        SuBuildSettingsPage::Descriptor pageDescriptor { QStringLiteral("rust/build/systems/cargo"),
                                                         descriptor.displayName,
                                                         descriptor.id,
                                                         false,
                                                         descriptor.tools,
                                                         descriptor.options };
        pageDescriptor.toolchainPreview = descriptor.toolchainPreview;
        SuBuildSettingsPage page { pageDescriptor };
        check(page.findChild<QComboBox*>(QStringLiteral("buildOption_build_cargo_defaultToolchain")) != nullptr,
              QStringLiteral("the Cargo page renders the default tool chain combo"));
    }

    QTemporaryDir directory;
    const QString projectDirectory = directory.path() + QStringLiteral("/project");
    const QString buildDirectory = directory.path() + QStringLiteral("/target");
    const QString cargoDefaultDirectory = projectDirectory + QStringLiteral("/target");
    check(adapter.defaultBuildDirectory(projectDirectory, QStringLiteral("debug")) == cargoDefaultDirectory &&
              adapter.defaultBuildDirectory(projectDirectory, QStringLiteral("release")) == cargoDefaultDirectory,
          QStringLiteral("Cargo places the profile directly under the project target directory"));
    check(!adapter.serviceCreatesBuildDirectory(),
          QStringLiteral("Cargo creates its target directory itself so it owns CACHEDIR.TAG"));
    check(writeFile(projectDirectory + QStringLiteral("/Cargo.toml"),
                    QByteArrayLiteral("[package]\nname = \"demo\"\nversion = \"0.1.0\"\nedition = \"2024\"\n")),
          QStringLiteral("the Cargo.toml fixture is written"));
    check(writeFile(projectDirectory + QStringLiteral("/src/main.rs"),
                    QByteArrayLiteral("fn main() { println!(\"hello\"); }\n")),
          QStringLiteral("the main.rs fixture is written"));

    SuBuildRequest request;
    request.projectName = QStringLiteral("demo");
    request.projectDirectory = projectDirectory;
    request.configuration.buildDirectory = buildDirectory;
    request.configuration.buildType = QStringLiteral("Debug");
    request.configuration.parallelJobs = 4;
    request.configuration.buildArguments = { QStringLiteral("--verbose") };
    request.configuration.options.insert(QStringLiteral("features"),
                                         QStringList { QStringLiteral("a"), QStringLiteral("b") });
    request.configuration.options.insert(QStringLiteral("locked"), true);
    request.tools.insert(QStringLiteral("cargo"), QStringLiteral("/opt/cargo"));

    const QList<SuBuildCommand> build = adapter.buildCommands(request);
    check(build.size() == 1 && build.first().program == QStringLiteral("/opt/cargo"),
          QStringLiteral("the build command uses the configured cargo"));
    const QStringList& arguments = build.first().arguments;
    check(arguments.first() == QStringLiteral("build") && arguments.contains(QStringLiteral("--manifest-path")) &&
              arguments.contains(projectDirectory + QStringLiteral("/Cargo.toml")),
          QStringLiteral("the build command points Cargo at the manifest"));
    check(arguments.contains(QStringLiteral("--target-dir")) && arguments.contains(buildDirectory),
          QStringLiteral("the build command uses the configured target directory"));
    check(arguments.contains(QStringLiteral("--jobs")) && arguments.contains(QStringLiteral("4")),
          QStringLiteral("the build command passes the parallel jobs"));
    check(arguments.contains(QStringLiteral("--features")) && arguments.contains(QStringLiteral("a,b")),
          QStringLiteral("the build command passes features"));
    check(arguments.contains(QStringLiteral("--locked")), QStringLiteral("the build command passes locked"));
    check(arguments.contains(QStringLiteral("--verbose")), QStringLiteral("the build command passes extra arguments"));

    const QList<SuBuildCommand> clean = adapter.cleanCommands(request);
    check(clean.size() == 1 && clean.first().arguments.first() == QStringLiteral("clean") &&
              argumentValue(clean.first().arguments, QStringLiteral("--target-dir")) == buildDirectory &&
              argumentValue(clean.first().arguments, QStringLiteral("--profile")) == QStringLiteral("dev") &&
              !clean.first().arguments.contains(QStringLiteral("--release")),
          QStringLiteral("the clean command uses the target directory and only the active Debug profile"));

    // Build and Clean resolve the profile the same way: Release uses Cargo's release profile,
    // the Cargo page's profile option wins over the build type, and a target triple scopes both
    // operations to the same artifacts.
    {
        SuBuildRequest releaseRequest = request;
        releaseRequest.configuration.buildType = QStringLiteral("Release");
        const QList<SuBuildCommand> releaseBuild = adapter.buildCommands(releaseRequest);
        check(releaseBuild.size() == 1 && releaseBuild.first().arguments.contains(QStringLiteral("--release")),
              QStringLiteral("the Release configuration builds with Cargo's release profile"));
        const QList<SuBuildCommand> releaseClean = adapter.cleanCommands(releaseRequest);
        check(releaseClean.size() == 1, QStringLiteral("the Release configuration has a clean command"));
        if (releaseClean.size() == 1)
        {
            check(argumentValue(releaseClean.first().arguments, QStringLiteral("--profile")) ==
                      QStringLiteral("release"),
                  QStringLiteral("the Release configuration cleans only the release profile"));
        }

        SuBuildRequest customRequest = request;
        customRequest.configuration.options.insert(QStringLiteral("profile"), QStringLiteral("bench"));
        customRequest.configuration.options.insert(QStringLiteral("target"),
                                                   QStringLiteral("aarch64-unknown-linux-gnu"));
        const QList<SuBuildCommand> customBuild = adapter.buildCommands(customRequest);
        check(customBuild.size() == 1 &&
                  argumentValue(customBuild.first().arguments, QStringLiteral("--profile")) ==
                      QStringLiteral("bench") &&
                  argumentValue(customBuild.first().arguments, QStringLiteral("--target")) ==
                      QStringLiteral("aarch64-unknown-linux-gnu"),
              QStringLiteral("the Cargo page profile and target apply to the build"));
        const QList<SuBuildCommand> customClean = adapter.cleanCommands(customRequest);
        check(customClean.size() == 1 &&
                  argumentValue(customClean.first().arguments, QStringLiteral("--profile")) ==
                      QStringLiteral("bench") &&
                  argumentValue(customClean.first().arguments, QStringLiteral("--target")) ==
                      QStringLiteral("aarch64-unknown-linux-gnu"),
              QStringLiteral("Clean mirrors the Cargo page profile and target"));
    }

    // rustc diagnostics: the header and its `-->` location arrive on separate lines.
    {
        std::unique_ptr<SuBuildDiagnosticParser> parser = adapter.createDiagnosticParser(request);
        check(parser != nullptr, QStringLiteral("the Cargo adapter creates its rustc-aware parser"));
        if (parser)
        {
            QList<SuBuildDiagnostic> diagnostics = parser->consume(
                SuBuildStream::Stdout, SuBuildPhase::Building,
                "error[E0308]: mismatched types\n"
                " --> src/main.rs:7:18\n"
                "  |\n"
                "7 |     let x: u32 = \"no\";\n"
                "  |            ---   ^^^^ expected `u32`, found `&str`\n"
                "\n");
            check(diagnostics.size() == 1, QStringLiteral("a rustc error header plus location yields one diagnostic"));
            if (diagnostics.size() == 1)
            {
                const SuBuildDiagnostic& diagnostic = diagnostics.first();
                check(diagnostic.path == projectDirectory + QStringLiteral("/src/main.rs") &&
                          diagnostic.line == 7 && diagnostic.column == 18,
                      QStringLiteral("the rustc location is resolved against the project"));
                check(diagnostic.severity == SuBuildSeverity::Error &&
                          diagnostic.code == QStringLiteral("E0308") &&
                          diagnostic.message == QStringLiteral("mismatched types"),
                      QStringLiteral("the rustc severity, code and message are captured"));
                check(diagnostic.source == QStringLiteral("compiler") &&
                          diagnostic.category == QStringLiteral("compile"),
                      QStringLiteral("rustc diagnostics keep the compiler/compile attribution"));
            }

            diagnostics = parser->consume(SuBuildStream::Stdout, SuBuildPhase::Building,
                                          "warning: unused variable: `unused`\n"
                                          " --> src/main.rs:2:9\n"
                                          "  |\n"
                                          "  = note: `#[warn(unused_variables)]` on by default\n"
                                          "\n"
                                          "error: aborting due to 1 previous error\n"
                                          "\n");
            check(diagnostics.size() == 1 && diagnostics.first().severity == SuBuildSeverity::Warning &&
                      diagnostics.first().line == 2 && diagnostics.first().column == 9 &&
                      diagnostics.first().message == QStringLiteral("unused variable: `unused`"),
                  QStringLiteral("a rustc warning is captured and the summary line is ignored"));

            diagnostics = parser->consume(SuBuildStream::Stdout, SuBuildPhase::Building,
                                          "note: function defined here\n"
                                          " --> src/main.rs:1:4\n"
                                          "\n");
            check(diagnostics.size() == 1 && diagnostics.first().severity == SuBuildSeverity::Note,
                  QStringLiteral("a located rustc note is captured"));

            diagnostics = parser->consume(SuBuildStream::Stdout, SuBuildPhase::Building,
                                          "error: linking with `cc` failed: exit status: 1\n"
                                          "  = note: `cc` failed\n"
                                          "\n");
            check(diagnostics.size() == 1 && diagnostics.first().path.isEmpty() &&
                      diagnostics.first().severity == SuBuildSeverity::Error &&
                      diagnostics.first().message.contains(QStringLiteral("linking with `cc`")),
                  QStringLiteral("a pathless rustc linker error becomes a project-level diagnostic"));

            parser->consume(SuBuildStream::Stdout, SuBuildPhase::Building,
                            "error[E0425]: cannot find value `x` in this scope\n");
            parser->reset();
            diagnostics = parser->consume(SuBuildStream::Stdout, SuBuildPhase::Building,
                                          " --> src/main.rs:3:5\n");
            check(diagnostics.isEmpty(), QStringLiteral("reset drops an unfinished rustc header"));
        }
    }

    // A stale setting could point at rustup itself; use its sibling cargo shim instead.
    const QString dispatchDirectory = directory.path() + QStringLiteral("/dispatch");
    const QString rustupPath = gusuTestInstallTool(dispatchDirectory, QStringLiteral("rustup"));
    const QString cargoShim = gusuTestInstallTool(dispatchDirectory, QStringLiteral("cargo"));
    check(!rustupPath.isEmpty() && !cargoShim.isEmpty(), QStringLiteral("the rustup dispatch fixtures are available"));
    SuBuildRequest staleRequest = request;
    staleRequest.tools.insert(QStringLiteral("cargo"), rustupPath);
    const QList<SuBuildCommand> staleBuild = adapter.buildCommands(staleRequest);
    check(staleBuild.first().program == cargoShim,
          QStringLiteral("a saved rustup path is redirected to the cargo shim"));

    // Cargo's build-script workspace is compiler plumbing: its executables must not reach the
    // Executables view or Run, while a normal target in the same target directory must.
    QTemporaryDir artifactDirectory;
    const QString artifactRoot = artifactDirectory.path();
    const QString targetDirectory = artifactRoot + QStringLiteral("/target/debug");
    check(!gusuTestInstallTool(targetDirectory, QStringLiteral("demo")).isEmpty(),
          QStringLiteral("the target executable fixture is written"));
    check(!gusuTestInstallTool(targetDirectory + QStringLiteral("/build/demo-123/out"),
                               QStringLiteral("build_script_build"))
               .isEmpty(),
          QStringLiteral("the build-script fixture is written"));
    check(
        !gusuTestInstallTool(targetDirectory + QStringLiteral("/build/demo-123/out"), QStringLiteral("generated-tool"))
             .isEmpty(),
        QStringLiteral("the generated-tool fixture is written"));
    SuBuildRequest artifactRequest = request;
    artifactRequest.projectDirectory = artifactRoot + QStringLiteral("/project");
    artifactRequest.configuration.buildDirectory = targetDirectory;
    const QList<SuBuildArtifact> artifacts = adapter.artifacts(artifactRequest);
    bool sawDemo = false;
    bool sawBuildScript = false;
    for (const SuBuildArtifact& artifact : artifacts)
    {
        sawDemo = sawDemo || artifact.targetName == QStringLiteral("demo");
        sawBuildScript = sawBuildScript || artifact.path.contains(QStringLiteral("/build/"));
    }
    check(sawDemo, QStringLiteral("Cargo artifacts keep the real target executable"));
    check(!sawBuildScript, QStringLiteral("Cargo build-script outputs are filtered"));

    // Cargo's fingerprint metadata is the test registry. The original layout keeps the test
    // harness in deps/; Cargo's build-directory layout keeps it in build/<pkg>/<hash>/out/.
    {
        const QString oldRoot = artifactRoot + QStringLiteral("/old/target");
        const QString oldProfile = oldRoot + QStringLiteral("/debug");
        const QString oldHash = QStringLiteral("0123456789abcdef");
        check(writeFile(oldProfile + QStringLiteral("/.fingerprint/demo-") + oldHash + QStringLiteral("/test-lib-demo"),
                        {}),
              QStringLiteral("the old-layout test fingerprint is written"));
        const QString oldHarness =
            gusuTestInstallTool(oldProfile + QStringLiteral("/deps"), QStringLiteral("demo-") + oldHash);
        check(!oldHarness.isEmpty(), QStringLiteral("the old-layout test harness is written"));

        SuBuildRequest oldRequest = request;
        oldRequest.projectDirectory = artifactRoot + QStringLiteral("/old/project");
        oldRequest.configuration.buildDirectory = oldRoot;
        const QHash<QString, QStringList> oldTests = adapter.testExecutables(oldRequest);
        check(oldTests.value(canonicalPath(oldHarness)).contains(QStringLiteral("demo")),
              QStringLiteral("the old-layout test harness is registered as a test"));

        bool sawOldHarness = false;
        for (const SuBuildArtifact& artifact : adapter.artifacts(oldRequest))
        {
            if (canonicalPath(artifact.path) != canonicalPath(oldHarness))
            {
                continue;
            }
            sawOldHarness = true;
            check(artifact.targetName == QStringLiteral("demo"),
                  QStringLiteral("the old-layout test harness uses the Cargo target name"));
        }
        check(sawOldHarness, QStringLiteral("the old-layout test harness stays in the artifact list"));
    }

    {
        const QString newRoot = artifactRoot + QStringLiteral("/new/target");
        const QString newProfile = newRoot + QStringLiteral("/debug");
        const QString newHash = QStringLiteral("fedcba9876543210");
        const QString unit = newProfile + QStringLiteral("/build/demo/") + newHash;
        check(writeFile(unit + QStringLiteral("/fingerprint/test-integration-test-integration"), {}),
              QStringLiteral("the build-layout test fingerprint is written"));
        const QString harness =
            gusuTestInstallTool(unit + QStringLiteral("/out"), QStringLiteral("integration-") + newHash);
        const QString generated = gusuTestInstallTool(unit + QStringLiteral("/out"), QStringLiteral("generated-tool"));
        const QString target = gusuTestInstallTool(newProfile, QStringLiteral("demo"));
        check(!harness.isEmpty(), QStringLiteral("the build-layout test harness is written"));
        check(!generated.isEmpty(), QStringLiteral("the build-layout generated helper is written"));
        check(!target.isEmpty(), QStringLiteral("the build-layout target executable is written"));

        SuBuildRequest newRequest = request;
        newRequest.projectDirectory = artifactRoot + QStringLiteral("/new/project");
        newRequest.configuration.buildDirectory = newRoot;
        const QHash<QString, QStringList> newTests = adapter.testExecutables(newRequest);
        const QString harnessPath = canonicalPath(harness);
        const QString generatedPath = canonicalPath(generated);
        check(newTests.value(harnessPath).contains(QStringLiteral("integration")),
              QStringLiteral("the build-layout test harness is registered as a test"));

        bool sawHarness = false;
        bool sawGenerated = false;
        bool sawTarget = false;
        for (const SuBuildArtifact& artifact : adapter.artifacts(newRequest))
        {
            const QString path = canonicalPath(artifact.path);
            sawHarness = sawHarness || path == harnessPath;
            sawGenerated = sawGenerated || path == generatedPath;
            sawTarget = sawTarget || path == canonicalPath(target);
            if (path == harnessPath)
            {
                check(artifact.targetName == QStringLiteral("integration"),
                      QStringLiteral("the build-layout test harness uses the Cargo target name"));
            }
        }
        check(sawHarness, QStringLiteral("the build-layout test harness survives the build/ filter"));
        check(!sawGenerated, QStringLiteral("a build-script helper in the same out/ directory is filtered"));
        check(sawTarget, QStringLiteral("the build-layout target executable is kept"));
    }

    // Real Cargo build when the tool is available.
    const QString cargo = QStandardPaths::findExecutable(QStringLiteral("cargo"));
    if (cargo.isEmpty())
    {
        QTextStream { stderr } << "skip: cargo is not installed\n";
        return failures == 0 ? 77 : 1;
    }

    SuBuildRequest realRequest;
    realRequest.projectName = QStringLiteral("demo");
    realRequest.projectDirectory = projectDirectory;
    realRequest.configuration.buildDirectory = buildDirectory;
    realRequest.configuration.buildType = QStringLiteral("Debug");
    realRequest.tools.insert(QStringLiteral("cargo"), cargo);

    const QList<SuBuildCommand> realBuild = adapter.buildCommands(realRequest);
    check(realBuild.size() == 1, QStringLiteral("the real build command exists"));
    QProcess process;
    process.setWorkingDirectory(projectDirectory);
    process.start(realBuild.first().program, realBuild.first().arguments);
    check(process.waitForStarted(10000) && process.waitForFinished(120000),
          QStringLiteral("the real cargo build runs"));
    check(process.exitStatus() == QProcess::NormalExit && process.exitCode() == 0,
          QStringLiteral("the real cargo build succeeds: %1")
              .arg(QString::fromLocal8Bit(process.readAllStandardError()).trimmed()));
    const QString realTarget = QDir { buildDirectory + QStringLiteral("/debug") }.filePath(QStringLiteral("demo") +
                                                                                           gusuTestExecutableSuffix());
    check(QFileInfo::exists(realTarget), QStringLiteral("Cargo produced the debug executable"));
    check(QFileInfo::exists(buildDirectory + QStringLiteral("/CACHEDIR.TAG")),
          QStringLiteral("Cargo created the target directory and wrote CACHEDIR.TAG"));

    // Real test metadata: Cargo's fingerprints must mark the unit and integration harnesses,
    // and the harness under Cargo's build/ layout must survive the artifact filter.
    check(writeFile(projectDirectory + QStringLiteral("/src/main.rs"),
                    QByteArrayLiteral("fn main() { println!(\"hello\"); }\n\n"
                                      "#[cfg(test)]\n"
                                      "mod tests {\n"
                                      "    #[test]\n"
                                      "    fn unit_works() { assert_eq!(2 + 2, 4); }\n"
                                      "}\n")),
          QStringLiteral("the unit-test fixture is written"));
    check(writeFile(projectDirectory + QStringLiteral("/tests/real_test.rs"),
                    QByteArrayLiteral("#[test]\nfn integration_works() { assert_eq!(3, 3); }\n")),
          QStringLiteral("the integration-test fixture is written"));

    QProcess testBuild;
    testBuild.setWorkingDirectory(projectDirectory);
    testBuild.start(cargo,
                    QStringList { QStringLiteral("test"), QStringLiteral("--no-run"), QStringLiteral("--manifest-path"),
                                  projectDirectory + QStringLiteral("/Cargo.toml"), QStringLiteral("--target-dir"),
                                  buildDirectory });
    check(testBuild.waitForStarted(10000) && testBuild.waitForFinished(180000),
          QStringLiteral("the real cargo test build runs"));
    check(testBuild.exitStatus() == QProcess::NormalExit && testBuild.exitCode() == 0,
          QStringLiteral("the real cargo test build succeeds: %1")
              .arg(QString::fromLocal8Bit(testBuild.readAllStandardError()).trimmed()));

    const QHash<QString, QStringList> realTests = adapter.testExecutables(realRequest);
    check(!realTests.isEmpty(), QStringLiteral("Cargo's fingerprint registry finds test harnesses"));
    const QList<SuBuildArtifact> realArtifacts = adapter.artifacts(realRequest);
    int matchedTests = 0;
    for (auto it = realTests.cbegin(); it != realTests.cend(); ++it)
    {
        for (const SuBuildArtifact& artifact : realArtifacts)
        {
            if (canonicalPath(artifact.path) == it.key())
            {
                ++matchedTests;
                check(it.value().contains(artifact.targetName),
                      QStringLiteral("the test harness carries its Cargo target name"));
                break;
            }
        }
    }
    check(matchedTests == realTests.size(),
          QStringLiteral("every registered test harness is present in the artifact list"));

    // Build release too so Clean can prove that the active Debug profile goes away while the
    // other profile and the Cargo-owned target directory stay.
    QProcess releaseBuild;
    releaseBuild.setWorkingDirectory(projectDirectory);
    releaseBuild.start(cargo, QStringList { QStringLiteral("build"), QStringLiteral("--release"),
                                           QStringLiteral("--manifest-path"),
                                           projectDirectory + QStringLiteral("/Cargo.toml"),
                                           QStringLiteral("--target-dir"), buildDirectory });
    check(releaseBuild.waitForStarted(10000) && releaseBuild.waitForFinished(120000),
          QStringLiteral("the real cargo release build runs"));
    check(releaseBuild.exitStatus() == QProcess::NormalExit && releaseBuild.exitCode() == 0,
          QStringLiteral("the real cargo release build succeeds: %1")
              .arg(QString::fromLocal8Bit(releaseBuild.readAllStandardError()).trimmed()));
    const QString releaseExecutable = QDir { buildDirectory + QStringLiteral("/release") }
                                          .filePath(QStringLiteral("demo") + gusuTestExecutableSuffix());
    check(QFileInfo::exists(releaseExecutable), QStringLiteral("Cargo produced the release executable"));

    const QList<SuBuildCommand> realClean = adapter.cleanCommands(realRequest);
    QProcess cleanProcess;
    cleanProcess.setWorkingDirectory(projectDirectory);
    cleanProcess.start(realClean.first().program, realClean.first().arguments);
    check(cleanProcess.waitForStarted(10000) && cleanProcess.waitForFinished(120000) && cleanProcess.exitCode() == 0,
          QStringLiteral("the real cargo clean succeeds"));
    check(!QFileInfo::exists(buildDirectory + QStringLiteral("/debug")),
          QStringLiteral("the real cargo clean removes the active Debug profile"));
    check(QFileInfo::exists(buildDirectory + QStringLiteral("/CACHEDIR.TAG")),
          QStringLiteral("the real cargo clean keeps the target directory"));
    check(QFileInfo::exists(releaseExecutable), QStringLiteral("the real cargo clean keeps the release profile"));

    return failures == 0 ? 0 : 1;
}
