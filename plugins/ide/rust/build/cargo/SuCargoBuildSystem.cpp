// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuCargoBuildSystem.h"

#include "PluginInfo.h"
#include "SuBuildArtifactScanner.h"
#include "SuBuildSettingsPage.h"
#include "SuBuildStepsPage.h"
#include "SuCargoOutputParser.h"
#include "SuCargoTestRegistry.h"
#include "SuProjectCreator.h"
#include "SuProject.h"
#include "SuProjectPreferences.h"

#include <QDir>
#include <QFileInfo>
#include <QSet>
#include <QStandardPaths>

#include <algorithm>

#include <QcwPluginManager.h>
#include <QcwPreferencesManager.h>

QT_BEGIN_NAMESPACE

namespace
{
/// rustup exposes cargo/rustc as symlinks to rustup and dispatches on argv[0]. An older
/// Detect could store `/usr/bin/rustup`; use its sibling (or PATH) instead of invoking rustup
/// with cargo arguments.
QString dispatchProgram(const QString& configured, const QString& expectedName)
{
    const QFileInfo info { configured };
    if (info.completeBaseName().compare(QStringLiteral("rustup"), Qt::CaseInsensitive) != 0)
    {
        return configured;
    }

    // Keep the configured tool's executable suffix: on Windows the sibling is cargo.exe,
    // not the extensionless cargo name that happens to be correct on Unix.
    QString siblingName = expectedName;
    const QString suffix = info.suffix();
    if (!suffix.isEmpty())
    {
        siblingName += QLatin1Char('.') + suffix;
    }
    const QString sibling = info.absolutePath() + QLatin1Char('/') + siblingName;
    if (QFileInfo { sibling }.isExecutable())
    {
        return sibling;
    }
    const QString onPath = QStandardPaths::findExecutable(expectedName);
    return onPath.isEmpty() ? configured : onPath;
}

SuBuildCommand cargoCommand(const SuBuildRequest& request, const QStringList& arguments)
{
    SuBuildCommand command;
    command.program = dispatchProgram(request.tools.value(QStringLiteral("cargo"), QStringLiteral("cargo")),
                                      QStringLiteral("cargo"));
    command.arguments = arguments;
    command.workingDirectory = request.projectDirectory;
    command.environment = request.configuration.environment;
    const QString toolchain = request.toolchainOptions.value(QStringLiteral("toolchain")).toString();
    if (!toolchain.isEmpty() && !command.environment.contains(QStringLiteral("RUSTUP_TOOLCHAIN")))
    {
        command.environment.insert(QStringLiteral("RUSTUP_TOOLCHAIN"), toolchain);
    }
    const QString rustc = request.tools.value(QStringLiteral("rustc"));
    if (!rustc.isEmpty() && !command.environment.contains(QStringLiteral("RUSTC")))
    {
        command.environment.insert(QStringLiteral("RUSTC"), dispatchProgram(rustc, QStringLiteral("rustc")));
    }
    return command;
}

QString manifestPath(const SuBuildRequest& request)
{
    return QDir { request.projectDirectory }.filePath(QStringLiteral("Cargo.toml"));
}

QString canonicalPath(const QString& path)
{
    const QFileInfo info { path };
    const QString canonical = info.canonicalFilePath();
    return canonical.isEmpty() ? info.absoluteFilePath() : canonical;
}

QStringList baseArguments(const SuBuildRequest& request)
{
    QStringList arguments { QStringLiteral("--manifest-path"), manifestPath(request) };
    if (!request.configuration.buildDirectory.isEmpty())
    {
        arguments << QStringLiteral("--target-dir") << request.configuration.buildDirectory;
    }
    return arguments;
}

/// The Cargo profile selected by the active build configuration. Debug uses Cargo's "dev"
/// profile, Release and MinSizeRel use "release", and the Cargo page's profile option overrides
/// the build type. Build and Clean share this selection so Clean removes only the profile that
/// this configuration builds.
QString activeProfile(const SuBuildRequest& request)
{
    const QString configuredProfile = request.configuration.options.value(QStringLiteral("profile")).toString();
    if (!configuredProfile.isEmpty())
    {
        return configuredProfile;
    }
    if (request.configuration.buildType.compare(QStringLiteral("release"), Qt::CaseInsensitive) == 0 ||
        request.configuration.buildType.compare(QStringLiteral("minsizerel"), Qt::CaseInsensitive) == 0)
    {
        return QStringLiteral("release");
    }
    return QStringLiteral("dev");
}
} // namespace

QCW_PLUGIN_IMPLEMENT(SuCargoBuildSystem, "gusu.SuCargoBuildSystem")

QString SuCargoBuildSystem::buildSystemId() const
{
    return QStringLiteral("cargo");
}

SuBuildSystemDescriptor SuCargoBuildSystem::descriptor() const
{
    SuBuildSystemDescriptor descriptor;
    descriptor.id = QStringLiteral("cargo");
    descriptor.displayName = tr("Cargo");
    descriptor.defaultToolchainId = QStringLiteral("rust");
    descriptor.hasConfigureStep = false;

    SuBuildToolSpec cargo;
    cargo.id = QStringLiteral("cargo");
    cargo.label = tr("Cargo executable:");
    cargo.executableNames = { QStringLiteral("cargo") };
    cargo.environmentVariable = QStringLiteral("CARGO");
    cargo.required = true;

    SuBuildSettingField parallelJobs;
    parallelJobs.key = QStringLiteral("parallelJobs");
    parallelJobs.label = tr("Parallel jobs:");
    parallelJobs.toolTip = tr("0 lets Cargo choose; passed as cargo --jobs.");
    parallelJobs.kind = SuBuildSettingKind::Integer;
    parallelJobs.defaultValue = 0;

    SuBuildSettingField buildArguments;
    buildArguments.key = QStringLiteral("buildArguments");
    buildArguments.label = tr("Extra build arguments:");
    buildArguments.toolTip = tr("Extra arguments passed to the cargo build command.");
    buildArguments.kind = SuBuildSettingKind::StringList;

    SuBuildSettingField defaultToolchain;
    defaultToolchain.key = QStringLiteral("defaultToolchain");
    defaultToolchain.label = tr("Default tool chain:");
    defaultToolchain.toolTip = tr("Selects a Rust tool chain from Tool Chains and sets RUSTUP_TOOLCHAIN. "
                                  "Empty uses the rustup default.");
    defaultToolchain.kind = SuBuildSettingKind::ToolchainChoice;
    defaultToolchain.toolchainProviderId = QStringLiteral("rust");

    SuBuildSettingField profile;
    profile.key = QStringLiteral("profile");
    profile.label = tr("Profile:");
    profile.toolTip = tr("Optional Cargo profile; empty uses dev or release from the configuration.");
    profile.kind = SuBuildSettingKind::Choice;
    profile.choices = { QString {}, QStringLiteral("dev"), QStringLiteral("release") };
    profile.editable = true;

    SuBuildSettingField features;
    features.key = QStringLiteral("features");
    features.label = tr("Features:");
    features.toolTip = tr("Space-separated Cargo features.");
    features.kind = SuBuildSettingKind::StringList;

    SuBuildSettingField target;
    target.key = QStringLiteral("target");
    target.label = tr("Target triple:");
    target.toolTip = tr("Optional cargo --target value.");
    target.kind = SuBuildSettingKind::Text;

    SuBuildSettingField locked;
    locked.key = QStringLiteral("locked");
    locked.label = tr("Require Cargo.lock to be up to date");
    locked.kind = SuBuildSettingKind::Boolean;
    locked.defaultValue = false;

    SuBuildSettingField offline;
    offline.key = QStringLiteral("offline");
    offline.label = tr("Run Cargo offline");
    offline.kind = SuBuildSettingKind::Boolean;
    offline.defaultValue = false;

    descriptor.tools = { cargo };
    descriptor.options = { parallelJobs, buildArguments, defaultToolchain, profile, features, target, locked,
                           offline };
    descriptor.toolchainPreview = [](const SuCompilerEntry& entry)
    {
        QStringList arguments;
        if (!entry.toolchainName.isEmpty())
        {
            arguments << QStringLiteral("RUSTUP_TOOLCHAIN=%1").arg(entry.toolchainName);
        }
        if (!entry.cxxCompiler.isEmpty())
        {
            arguments << QStringLiteral("rustc: %1").arg(entry.cxxCompiler);
        }
        return arguments;
    };
    return descriptor;
}

void SuCargoBuildSystem::doRegisterContributions()
{
    const SuBuildSystemDescriptor systemDescriptor = descriptor();
    SuBuildSettingsPage::Descriptor pageDescriptor { QStringLiteral("rust/build/systems/cargo"),
                                                     systemDescriptor.displayName,
                                                     systemDescriptor.id,
                                                     false,
                                                     systemDescriptor.tools,
                                                     systemDescriptor.options };
    pageDescriptor.toolchainPreview = systemDescriptor.toolchainPreview;

    if (!preferencesManager->getPage(pageDescriptor.group))
    {
        auto* page = new SuBuildSettingsPage { pageDescriptor };
        if (!preferencesManager->registerPage(page))
        {
            delete page;
        }
    }

    SuProjectPreferences::registerPage(
        pageDescriptor.group, [this, pageDescriptor](SuProject* project, QWidget* parent) -> QcwPreferencesPage*
    {
        auto* creator = pluginManager->getPluginT<SuProjectCreator>(project->type());
        if (!creator || creator->buildSystemId() != QStringLiteral("cargo"))
        {
            return nullptr;
        }
        return new SuBuildSettingsPage { pageDescriptor, project, parent };
    });

    SuProjectPreferences::registerPage(QStringLiteral("rust/build/systems/cargo/steps"),
                                       [this](SuProject* project, QWidget* parent) -> QcwPreferencesPage*
    {
        auto* creator = pluginManager->getPluginT<SuProjectCreator>(project->type());
        if (!creator || creator->buildSystemId() != QStringLiteral("cargo"))
        {
            return nullptr;
        }
        return new SuBuildStepsPage { QStringLiteral("rust/build/systems/cargo/steps"), project, parent };
    });
}

QList<SuBuildCommand> SuCargoBuildSystem::configureCommands(const SuBuildRequest&) const
{
    return {};
}

QList<SuBuildCommand> SuCargoBuildSystem::buildCommands(const SuBuildRequest& request) const
{
    QStringList arguments { QStringLiteral("build") };
    arguments << baseArguments(request);

    const QString profile = activeProfile(request);
    if (profile == QLatin1String { "release" })
    {
        arguments << QStringLiteral("--release");
    }
    else if (profile != QLatin1String { "dev" })
    {
        arguments << QStringLiteral("--profile") << profile;
    }

    if (request.configuration.parallelJobs > 0)
    {
        arguments << QStringLiteral("--jobs") << QString::number(request.configuration.parallelJobs);
    }

    const QStringList features = request.configuration.options.value(QStringLiteral("features")).toStringList();
    if (!features.isEmpty())
    {
        arguments << QStringLiteral("--features") << features.join(QLatin1Char(','));
    }

    const QString target = request.configuration.options.value(QStringLiteral("target")).toString();
    if (!target.isEmpty())
    {
        arguments << QStringLiteral("--target") << target;
    }
    if (request.configuration.options.value(QStringLiteral("locked"), false).toBool())
    {
        arguments << QStringLiteral("--locked");
    }
    if (request.configuration.options.value(QStringLiteral("offline"), false).toBool())
    {
        arguments << QStringLiteral("--offline");
    }

    arguments << request.configuration.buildArguments;
    return { cargoCommand(request, arguments) };
}

QList<SuBuildCommand> SuCargoBuildSystem::cleanCommands(const SuBuildRequest& request) const
{
    QStringList arguments { QStringLiteral("clean") };
    arguments << baseArguments(request);
    // Clean only the active configuration's profile, like C/C++ Clean removes only its
    // configuration's build directory. Without this, `cargo clean` deletes every profile and
    // the target directory itself.
    arguments << QStringLiteral("--profile") << activeProfile(request);
    const QString target = request.configuration.options.value(QStringLiteral("target")).toString();
    if (!target.isEmpty())
    {
        arguments << QStringLiteral("--target") << target;
    }
    return { cargoCommand(request, arguments) };
}

QList<SuBuildCommand> SuCargoBuildSystem::installCommands(const SuBuildRequest& request) const
{
    QStringList arguments { QStringLiteral("install"), QStringLiteral("--path"), request.projectDirectory };
    if (!request.configuration.buildDirectory.isEmpty())
    {
        arguments << QStringLiteral("--root") << request.configuration.buildDirectory;
    }
    return { cargoCommand(request, arguments) };
}

QString SuCargoBuildSystem::defaultBuildDirectory(const QString& projectDirectory,
                                                   const QString& configurationId) const
{
    Q_UNUSED(configurationId)
    // Cargo appends its own profile directory (debug, release, a custom profile) below
    // --target-dir. Using <project>/build/<configuration-id> as the target dir would make the
    // standard configurations produce build/debug/debug and build/release/release; the shared
    // Cargo target directory keeps the profile as the only layer under target/. "target" is
    // also Cargo's conventional directory, so existing Rust .gitignore files cover it and it
    // does not collide with a project's generic build/ directory.
    return QDir { projectDirectory }.filePath(QStringLiteral("target"));
}

bool SuCargoBuildSystem::isConfigured(const SuBuildRequest&) const
{
    return true;
}

std::unique_ptr<SuBuildDiagnosticParser> SuCargoBuildSystem::createDiagnosticParser(const SuBuildRequest& request) const
{
    return std::make_unique<SuCargoOutputParser>(request.projectDirectory);
}

QList<SuBuildArtifact> SuCargoBuildSystem::artifacts(const SuBuildRequest& request) const
{
    QList<SuBuildArtifact> artifacts = SuBuildArtifactScanner::scan(request);
    const QHash<QString, QStringList> tests = testExecutables(request);
    QSet<QString> testPaths;
    for (auto it = tests.cbegin(); it != tests.cend(); ++it)
    {
        testPaths.insert(it.key());
    }

    const QDir buildDirectory { request.configuration.buildDirectory };

    // Cargo puts build-script executables and their generated helpers under
    // `<target-dir>/<profile>/build/`. A test harness now lives there too (Cargo's build
    // directory layout); keep exactly the ones Cargo's fingerprint registry named and drop
    // the rest as compiler plumbing. Test harnesses from the original `deps/` layout are not
    // under `build/`, so they pass this filter and the build service marks them later.
    for (SuBuildArtifact& artifact : artifacts)
    {
        const auto test = tests.constFind(canonicalPath(artifact.path));
        if (test != tests.constEnd() && !test->isEmpty())
        {
            artifact.targetName = test->first();
        }
    }

    artifacts.erase(std::remove_if(artifacts.begin(), artifacts.end(),
                                   [&buildDirectory, &testPaths](const SuBuildArtifact& artifact)
    {
        const QString fileName = QFileInfo { artifact.path }.fileName();
        if (fileName.startsWith(QStringLiteral("build_script_build")) ||
            fileName.startsWith(QStringLiteral("build-script-build")))
        {
            return true;
        }

        if (buildDirectory.isEmpty())
        {
            return false;
        }

        const QString relative = buildDirectory.relativeFilePath(artifact.path);
        if (!relative.split(QLatin1Char('/')).contains(QStringLiteral("build")))
        {
            return false;
        }
        return !testPaths.contains(canonicalPath(artifact.path));
    }),
                    artifacts.end());
    return artifacts;
}

QHash<QString, QStringList> SuCargoBuildSystem::testExecutables(const SuBuildRequest& request) const
{
    return SuCargoTestRegistry::testExecutables(request.configuration.buildDirectory);
}

QT_END_NAMESPACE
