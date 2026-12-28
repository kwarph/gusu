// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuCppCMakeBuildSystem.h"

#include "PluginInfo.h"
#include "SuBuildOutputParser.h"
#include "SuCmakeFileApi.h"
#include "SuCmakeTestRegistry.h"
#include "SuBuildSettingsPage.h"
#include "SuBuildStepsPage.h"
#include "SuProject.h"
#include "SuProjectCreator.h"
#include "SuProjectPreferences.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>

#include <QcwPluginManager.h>
#include <QcwPreferencesManager.h>

QT_BEGIN_NAMESPACE

namespace
{

SuBuildCommand command(const SuBuildRequest& request, const QStringList& arguments)
{
    SuBuildCommand command;
    command.program = request.tools.value(QStringLiteral("cmake"), QStringLiteral("cmake"));
    command.arguments = arguments;
    command.workingDirectory = request.projectDirectory;
    command.environment = request.configuration.environment;
    return command;
}

/// One value from a CMake cache file; empty when the cache or the key is absent.
QString cacheValue(const QString& cachePath, const QString& key)
{
    QFile cache { cachePath };
    if (!cache.open(QIODevice::ReadOnly | QIODevice::Text))
    {
        return {};
    }

    const QByteArray prefix = key.toUtf8() + ':';
    while (!cache.atEnd())
    {
        const QByteArray line = cache.readLine();
        if (!line.startsWith(prefix))
        {
            continue;
        }
        const int equals = line.indexOf('=');
        if (equals >= 0)
        {
            return QString::fromUtf8(line.mid(equals + 1)).trimmed();
        }
    }
    return {};
}

/// The -D arguments a compiler toolchain contributes. Shared by the adapter and the page
/// preview so what the user sees is what configure receives.
QStringList cmakeToolchainArguments(const QString& cCompiler,
                                    const QString& cxxCompiler,
                                    const QString& toolchainFile,
                                    const QString& sysroot,
                                    const QString& target)
{
    QStringList arguments;
    if (!toolchainFile.isEmpty())
    {
        arguments << QStringLiteral("-DCMAKE_TOOLCHAIN_FILE:FILEPATH=%1").arg(toolchainFile);
    }
    if (!cCompiler.isEmpty())
    {
        arguments << QStringLiteral("-DCMAKE_C_COMPILER:FILEPATH=%1").arg(cCompiler);
    }
    if (!cxxCompiler.isEmpty())
    {
        arguments << QStringLiteral("-DCMAKE_CXX_COMPILER:FILEPATH=%1").arg(cxxCompiler);
    }
    if (!sysroot.isEmpty())
    {
        arguments << QStringLiteral("-DCMAKE_SYSROOT=%1").arg(sysroot);
    }
    if (!target.isEmpty())
    {
        arguments << QStringLiteral("-DCMAKE_C_COMPILER_TARGET=%1").arg(target)
                  << QStringLiteral("-DCMAKE_CXX_COMPILER_TARGET=%1").arg(target);
    }
    return arguments;
}

} // namespace

QCW_PLUGIN_IMPLEMENT(SuCppCMakeBuildSystem, "gusu.SuCppCMakeBuildSystem")

QString SuCppCMakeBuildSystem::buildSystemId() const
{
    return QStringLiteral("cmake");
}

SuBuildSystemDescriptor SuCppCMakeBuildSystem::descriptor() const
{
    SuBuildSystemDescriptor descriptor;
    descriptor.id = QStringLiteral("cmake");
    descriptor.displayName = tr("CMake");
    descriptor.defaultToolchainId = QStringLiteral("cpp");
    descriptor.hasConfigureStep = true;

    SuBuildToolSpec cmake;
    cmake.id = QStringLiteral("cmake");
    cmake.label = tr("CMake executable:");
    cmake.executableNames = { QStringLiteral("cmake") };
    cmake.environmentVariable = QStringLiteral("CMAKE");
    cmake.required = true;

    SuBuildToolSpec ninja;
    ninja.id = QStringLiteral("ninja");
    ninja.label = tr("Ninja executable:");
    ninja.executableNames = { QStringLiteral("ninja") };
    ninja.environmentVariable = QStringLiteral("NINJA");
    ninja.required = false;

    SuBuildToolSpec make;
    make.id = QStringLiteral("make");
    make.label = tr("Make executable:");
    make.executableNames = { QStringLiteral("make") };
    make.environmentVariable = QStringLiteral("MAKE");
    make.required = false;

    SuBuildSettingField parallelJobs;
    parallelJobs.key = QStringLiteral("parallelJobs");
    parallelJobs.label = tr("Parallel jobs:");
    parallelJobs.toolTip = tr("0 lets the build tool choose; passed as cmake --build --parallel.");
    parallelJobs.kind = SuBuildSettingKind::Integer;
    parallelJobs.defaultValue = 0;

    SuBuildSettingField buildArguments;
    buildArguments.key = QStringLiteral("buildArguments");
    buildArguments.label = tr("Extra build arguments:");
    buildArguments.toolTip = tr("Extra arguments passed to the native build command.");
    buildArguments.kind = SuBuildSettingKind::StringList;

    SuBuildSettingField defaultToolchain;
    defaultToolchain.key = QStringLiteral("defaultToolchain");
    defaultToolchain.label = tr("Default tool chain:");
    defaultToolchain.toolTip = tr("Injects CMAKE_C_COMPILER and CMAKE_CXX_COMPILER from the selected "
                                  "C/C++ tool chain. Empty lets CMake detect the compiler.");
    defaultToolchain.kind = SuBuildSettingKind::ToolchainChoice;
    defaultToolchain.toolchainProviderId = QStringLiteral("cpp");

    SuBuildSettingField generator;
    generator.key = QStringLiteral("generator");
    generator.label = tr("Generator:");
    generator.toolTip = tr("CMake -G generator passed to configure. Leave empty for the platform default.");
    generator.kind = SuBuildSettingKind::Choice;
    generator.choices = { QString {},
                          QStringLiteral("Ninja"),
                          QStringLiteral("Unix Makefiles"),
                          QStringLiteral("Ninja Multi-Config"),
                          QStringLiteral("Visual Studio 17 2022"),
                          QStringLiteral("Xcode") };
    generator.editable = true;

    SuBuildSettingField exportCompileCommands;
    exportCompileCommands.key = QStringLiteral("exportCompileCommands");
    exportCompileCommands.label = tr("Export compile_commands.json");
    exportCompileCommands.toolTip = tr("Pass -DCMAKE_EXPORT_COMPILE_COMMANDS=ON to configure.");
    exportCompileCommands.kind = SuBuildSettingKind::Boolean;
    exportCompileCommands.defaultValue = true;

    SuBuildSettingField configureArguments;
    configureArguments.key = QStringLiteral("configureArguments");
    configureArguments.label = tr("Extra configure arguments:");
    configureArguments.toolTip = tr("Additional arguments appended to the cmake configure command.");
    configureArguments.kind = SuBuildSettingKind::StringList;

    SuBuildSettingField configureAfterSave;
    configureAfterSave.key = QStringLiteral("configureAfterSave");
    configureAfterSave.label = tr("Reconfigure after saving a CMake file");
    configureAfterSave.toolTip = tr("Runs a background configure after a CMakeLists.txt or *.cmake save; skipped "
                                    "while another build is running and ignored while the setting above is off.");
    configureAfterSave.kind = SuBuildSettingKind::Boolean;
    configureAfterSave.defaultValue = true;

    descriptor.tools = { cmake, ninja, make };
    descriptor.options = { parallelJobs,          buildArguments,     defaultToolchain,  generator,
                           exportCompileCommands, configureArguments, configureAfterSave };
    descriptor.toolchainPreview = [](const SuCompilerEntry& entry)
    {
        return cmakeToolchainArguments(entry.cCompiler, entry.cxxCompiler, entry.toolchainFile, entry.sysroot,
                                       entry.targetTriple);
    };
    return descriptor;
}

void SuCppCMakeBuildSystem::doRegisterContributions()
{
    const SuBuildSystemDescriptor systemDescriptor = descriptor();
    SuBuildSettingsPage::Descriptor pageDescriptor { QStringLiteral("cpp/build/systems/cmake"),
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
        if (!creator || creator->buildSystemId() != QStringLiteral("cmake"))
        {
            return nullptr;
        }
        return new SuBuildSettingsPage { pageDescriptor, project, parent };
    });

    // The steps page is CMake-specific (its System rows are CMake's configure/build/install/clean
    // commands), so it sits below the CMake page: C/C++ > Build Systems > CMake > Steps.
    SuProjectPreferences::registerPage(QStringLiteral("cpp/build/systems/cmake/steps"),
                                       [this](SuProject* project, QWidget* parent) -> QcwPreferencesPage*
    {
        auto* creator = pluginManager->getPluginT<SuProjectCreator>(project->type());
        if (!creator || creator->buildSystemId() != QStringLiteral("cmake"))
        {
            return nullptr;
        }
        return new SuBuildStepsPage { QStringLiteral("cpp/build/systems/cmake/steps"), project, parent };
    });
}

bool SuCppCMakeBuildSystem::invalidateConfiguration(const SuBuildRequest& request, QString* reason)
{
    if (reason)
    {
        reason->clear();
    }

    const QDir buildDirectory { request.configuration.buildDirectory };
    const QString cachePath = buildDirectory.filePath(QStringLiteral("CMakeCache.txt"));
    if (!QFileInfo::exists(cachePath))
    {
        return false;
    }

    const auto samePath = [](const QString& left, const QString& right)
    {
        const QFileInfo leftInfo { left };
        const QFileInfo rightInfo { right };
        const QString leftPath =
            leftInfo.canonicalFilePath().isEmpty() ? leftInfo.absoluteFilePath() : leftInfo.canonicalFilePath();
        const QString rightPath =
            rightInfo.canonicalFilePath().isEmpty() ? rightInfo.absoluteFilePath() : rightInfo.canonicalFilePath();
        return leftPath == rightPath;
    };

    QStringList changes;
    const QString generator = request.configuration.options.value(QStringLiteral("generator")).toString();
    const QString cachedGenerator = cacheValue(cachePath, QStringLiteral("CMAKE_GENERATOR"));
    if (!generator.isEmpty() && !cachedGenerator.isEmpty() && cachedGenerator != generator)
    {
        changes.append(tr("generator '%1' -> '%2'").arg(cachedGenerator, generator));
    }

    const QString cCompiler = request.tools.value(QStringLiteral("cc"));
    const QString cachedCCompiler = cacheValue(cachePath, QStringLiteral("CMAKE_C_COMPILER"));
    if (!cCompiler.isEmpty() && !cachedCCompiler.isEmpty() && !samePath(cachedCCompiler, cCompiler))
    {
        changes.append(tr("C compiler '%1' -> '%2'").arg(cachedCCompiler, cCompiler));
    }

    const QString cppCompiler = request.tools.value(QStringLiteral("c++"));
    const QString cachedCppCompiler = cacheValue(cachePath, QStringLiteral("CMAKE_CXX_COMPILER"));
    if (!cppCompiler.isEmpty() && !cachedCppCompiler.isEmpty() && !samePath(cachedCppCompiler, cppCompiler))
    {
        changes.append(tr("C++ compiler '%1' -> '%2'").arg(cachedCppCompiler, cppCompiler));
    }

    const QString toolchainFile = request.toolchainOptions.value(QStringLiteral("toolchainFile")).toString();
    const QString cachedToolchainFile = cacheValue(cachePath, QStringLiteral("CMAKE_TOOLCHAIN_FILE"));
    if (!toolchainFile.isEmpty() && !cachedToolchainFile.isEmpty() && !samePath(cachedToolchainFile, toolchainFile))
    {
        changes.append(tr("toolchain file '%1' -> '%2'").arg(cachedToolchainFile, toolchainFile));
    }

    if (changes.isEmpty())
    {
        return false;
    }

    QFile::remove(cachePath);
    QDir { buildDirectory.filePath(QStringLiteral("CMakeFiles")) }.removeRecursively();
    if (reason)
    {
        *reason = tr("Build configuration changed (%1); the CMake cache was cleared and will be regenerated.")
                      .arg(changes.join(QStringLiteral("; ")));
    }
    return true;
}

QList<SuBuildCommand> SuCppCMakeBuildSystem::configureCommands(const SuBuildRequest& request) const
{
    QStringList arguments { QStringLiteral("-S"), request.projectDirectory, QStringLiteral("-B"),
                            request.configuration.buildDirectory };

    const QString generator = request.configuration.options.value(QStringLiteral("generator")).toString();
    if (!generator.isEmpty())
    {
        arguments << QStringLiteral("-G") << generator;
    }
    if (!request.configuration.buildType.isEmpty())
    {
        arguments << QStringLiteral("-DCMAKE_BUILD_TYPE=%1").arg(request.configuration.buildType);
    }
    arguments << cmakeToolchainArguments(request.tools.value(QStringLiteral("cc")),
                                         request.tools.value(QStringLiteral("c++")),
                                         request.toolchainOptions.value(QStringLiteral("toolchainFile")).toString(),
                                         request.toolchainOptions.value(QStringLiteral("sysroot")).toString(),
                                         request.toolchainOptions.value(QStringLiteral("target")).toString());
    if (request.configuration.options.value(QStringLiteral("exportCompileCommands"), true).toBool())
    {
        arguments << QStringLiteral("-DCMAKE_EXPORT_COMPILE_COMMANDS=ON");
    }

    // Point CMake at the configured native tool instead of letting it search PATH again.
    QString makeProgram;
    if (generator.contains(QStringLiteral("Ninja"), Qt::CaseInsensitive))
    {
        makeProgram = request.tools.value(QStringLiteral("ninja"));
    }
    else if (generator.contains(QStringLiteral("Makefile"), Qt::CaseInsensitive))
    {
        makeProgram = request.tools.value(QStringLiteral("make"));
    }
    if (!makeProgram.isEmpty())
    {
        arguments << QStringLiteral("-DCMAKE_MAKE_PROGRAM=%1").arg(makeProgram);
    }

    arguments << request.configuration.options.value(QStringLiteral("configureArguments")).toStringList();

    return { command(request, arguments) };
}

QList<SuBuildCommand> SuCppCMakeBuildSystem::buildCommands(const SuBuildRequest& request) const
{
    QStringList arguments { QStringLiteral("--build"), request.configuration.buildDirectory };
    if (!request.configuration.buildType.isEmpty())
    {
        arguments << QStringLiteral("--config") << request.configuration.buildType;
    }
    if (!request.configuration.targets.isEmpty())
    {
        arguments << QStringLiteral("--target") << request.configuration.targets;
    }
    if (request.configuration.parallelJobs > 0)
    {
        arguments << QStringLiteral("--parallel") << QString::number(request.configuration.parallelJobs);
    }
    if (!request.configuration.buildArguments.isEmpty())
    {
        arguments << QStringLiteral("--") << request.configuration.buildArguments;
    }

    return { command(request, arguments) };
}

bool SuCppCMakeBuildSystem::isConfigured(const SuBuildRequest& request) const
{
    const QDir buildDirectory { request.configuration.buildDirectory };
    const QString cachePath = buildDirectory.filePath(QStringLiteral("CMakeCache.txt"));

    // A failed/partial configure can leave a cache without the project name; invoking a
    // clean target then produces CMake's "could not find CMAKE_PROJECT_NAME in Cache" error.
    if (cacheValue(cachePath, QStringLiteral("CMAKE_PROJECT_NAME")).isEmpty())
    {
        return false;
    }

    // The cache alone can be left behind by a configure that never reached generation (or by a
    // tool wrapper that returned success without running CMake). Require the generator's own
    // entry point as well, so Clean and the post-configure check do not trust a half-written
    // directory.
    const QString generator = cacheValue(cachePath, QStringLiteral("CMAKE_GENERATOR"));
    if (generator.isEmpty())
    {
        return false;
    }
    if (generator.contains(QStringLiteral("Ninja"), Qt::CaseInsensitive))
    {
        return QFileInfo::exists(buildDirectory.filePath(QStringLiteral("build.ninja")));
    }
    if (generator.contains(QStringLiteral("Makefiles"), Qt::CaseInsensitive))
    {
        return QFileInfo::exists(buildDirectory.filePath(QStringLiteral("Makefile")));
    }
    if (generator.contains(QStringLiteral("Visual Studio"), Qt::CaseInsensitive))
    {
        return !buildDirectory.entryList({ QStringLiteral("*.sln") }, QDir::Files).isEmpty();
    }
    if (generator.contains(QStringLiteral("Xcode"), Qt::CaseInsensitive))
    {
        return !buildDirectory
                    .entryList({ QStringLiteral("*.xcodeproj") }, QDir::Dirs | QDir::Files | QDir::NoDotAndDotDot)
                    .isEmpty();
    }

    // Other generators do not have a portable entry-point name; the project name in the cache
    // is the best available signal.
    return true;
}

QList<SuBuildCommand> SuCppCMakeBuildSystem::cleanCommands(const SuBuildRequest& request) const
{
    QStringList arguments { QStringLiteral("--build"), request.configuration.buildDirectory, QStringLiteral("--target"),
                            QStringLiteral("clean") };
    if (!request.configuration.buildType.isEmpty())
    {
        arguments << QStringLiteral("--config") << request.configuration.buildType;
    }
    return { command(request, arguments) };
}

QList<SuBuildCommand> SuCppCMakeBuildSystem::installCommands(const SuBuildRequest& request) const
{
    QStringList arguments { QStringLiteral("--install"), request.configuration.buildDirectory };
    if (!request.configuration.buildType.isEmpty())
    {
        arguments << QStringLiteral("--config") << request.configuration.buildType;
    }
    return { command(request, arguments) };
}

bool SuCppCMakeBuildSystem::prepareBuildDirectory(const SuBuildRequest& request, QString* error)
{
    return SuCmakeFileApi::writeQuery(request.configuration.buildDirectory, error);
}

QList<SuBuildArtifact> SuCppCMakeBuildSystem::artifacts(const SuBuildRequest& request) const
{
    return SuCmakeFileApi::artifacts(request);
}

QHash<QString, QStringList> SuCppCMakeBuildSystem::testExecutables(const SuBuildRequest& request) const
{
    return SuCmakeTestRegistry::testExecutables(request.configuration.buildDirectory);
}

std::unique_ptr<SuBuildDiagnosticParser>
SuCppCMakeBuildSystem::createDiagnosticParser(const SuBuildRequest& request) const
{
    return std::make_unique<SuBuildOutputParser>(request.projectDirectory);
}

QT_END_NAMESPACE
