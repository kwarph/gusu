// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuCppMakeBuildSystem.h"

#include "PluginInfo.h"
#include "SuBuildArtifactScanner.h"
#include "SuBuildSettingsPage.h"
#include "SuBuildStepsPage.h"
#include "SuMakeOutputParser.h"
#include "SuMakefile.h"
#include "SuProject.h"
#include "SuProjectCreator.h"
#include "SuProjectPreferences.h"

#include <QDir>
#include <QFileInfo>
#include <QSet>

#include <QcwPluginManager.h>
#include <QcwPreferencesManager.h>

QT_BEGIN_NAMESPACE

namespace
{

QString configuredMakefile(const SuBuildRequest& request)
{
    return request.configuration.options.value(QStringLiteral("makefile")).toString().trimmed();
}

/// A plain Makefile normally lives in the project root, but an out-of-tree build can put one
/// in the configured build directory. Prefer that directory only when it actually has one.
QString configurationBuildDirectory(const QString& projectDirectory, const QString& configurationId)
{
    const QString root = QDir { projectDirectory }.absolutePath();
    QString capitalised = configurationId;
    if (!capitalised.isEmpty())
    {
        capitalised[0] = capitalised.at(0).toUpper();
    }
    for (const QString& relative : { QStringLiteral("build/%1").arg(configurationId),
                                     QStringLiteral("build/%1").arg(capitalised),
                                     capitalised, configurationId })
    {
        const QString candidate = QDir { root }.filePath(relative);
        if (!SuMakefile::locate(candidate).isEmpty())
        {
            return candidate;
        }
    }
    return root;
}

QString workingDirectoryFor(const SuBuildRequest& request)
{
    const QString buildDirectory = request.configuration.buildDirectory;
    if (!buildDirectory.isEmpty() && !SuMakefile::locate(buildDirectory).isEmpty())
    {
        return buildDirectory;
    }
    return request.projectDirectory;
}

QString makefileFor(const SuBuildRequest& request)
{
    const QString configured = configuredMakefile(request);
    if (!configured.isEmpty())
    {
        return SuMakefile::locate(request.projectDirectory, configured);
    }
    return SuMakefile::locate(workingDirectoryFor(request));
}

QString compilerCommand(const QString& path, const SuBuildRequest& request)
{
    if (path.isEmpty())
    {
        return {};
    }

    QStringList parts { path };
    const QString sysroot = request.toolchainOptions.value(QStringLiteral("sysroot")).toString();
    if (!sysroot.isEmpty())
    {
        parts << QStringLiteral("--sysroot=%1").arg(sysroot);
    }
    const QString target = request.toolchainOptions.value(QStringLiteral("target")).toString();
    if (!target.isEmpty())
    {
        parts << QStringLiteral("--target=%1").arg(target);
    }
    return parts.join(QLatin1Char(' '));
}

/**
 * Make has no toolchain flag model: CC/CXX are the only portable injection point. The flags are
 * part of the compiler command so a Makefile's own CFLAGS/CXXFLAGS are preserved. An explicit
 * environment value wins over the selected tool chain.
 */
void applyCompilerEnvironment(const SuBuildRequest& request, QMap<QString, QString>* environment)
{
    const QString cc = compilerCommand(request.tools.value(QStringLiteral("cc")), request);
    if (!cc.isEmpty() && !environment->contains(QStringLiteral("CC")))
    {
        environment->insert(QStringLiteral("CC"), cc);
    }

    const QString cxx = compilerCommand(request.tools.value(QStringLiteral("c++")), request);
    if (!cxx.isEmpty() && !environment->contains(QStringLiteral("CXX")))
    {
        environment->insert(QStringLiteral("CXX"), cxx);
    }
}

SuBuildCommand makeCommand(const SuBuildRequest& request, const QStringList& arguments)
{
    SuBuildCommand command;
    command.program = request.tools.value(QStringLiteral("make"), QStringLiteral("make"));
    command.arguments = arguments;
    command.workingDirectory = workingDirectoryFor(request);
    command.environment = request.configuration.environment;
    applyCompilerEnvironment(request, &command.environment);
    return command;
}

/// The make arguments shared by Build and the Bear-wrapped Configure run.
QStringList makeBuildArguments(const SuBuildRequest& request)
{
    QStringList arguments;
    if (!configuredMakefile(request).isEmpty())
    {
        arguments << QStringLiteral("-f") << makefileFor(request);
    }
    if (request.configuration.parallelJobs > 0)
    {
        arguments << QStringLiteral("-j") << QString::number(request.configuration.parallelJobs);
    }
    // Make has no standard build-type variable. Pass the configuration's buildType under a
    // project-configurable name (default BUILD_TYPE); a Makefile that does not use it ignores
    // the assignment. User buildArguments come last, so they can override it.
    QString buildTypeVariable = request.configuration.options.contains(QStringLiteral("buildTypeVariable")) ?
                                    request.configuration.options.value(QStringLiteral("buildTypeVariable")).toString().trimmed() :
                                    QStringLiteral("BUILD_TYPE");
    if (!buildTypeVariable.isEmpty() && !buildTypeVariable.contains(QLatin1Char('=')) &&
        !buildTypeVariable.contains(QLatin1Char(' ')) && !request.configuration.buildType.isEmpty())
    {
        arguments << QStringLiteral("%1=%2").arg(buildTypeVariable, request.configuration.buildType);
    }
    arguments << request.configuration.targets;
    arguments << request.configuration.buildArguments;
    return arguments;
}

QStringList toolchainPreview(const SuCompilerEntry& entry)
{
    QStringList lines;
    if (!entry.cCompiler.isEmpty())
    {
        lines << QStringLiteral("CC=%1").arg(entry.cCompiler);
    }
    if (!entry.cxxCompiler.isEmpty())
    {
        lines << QStringLiteral("CXX=%1").arg(entry.cxxCompiler);
    }
    return lines;
}

QString canonicalPath(const QString& path)
{
    const QFileInfo info { path };
    const QString canonical = info.canonicalFilePath();
    return canonical.isEmpty() ? info.absoluteFilePath() : canonical;
}

/// The artifact kind a file name implies. Only executable files are runnable, so object files
/// and archives stay out of the Executables view; shared libraries keep their kind when the
/// filesystem marks them executable (the same rule CMake's File API artifacts follow).
SuBuildArtifactKind kindForFile(const QFileInfo& info)
{
    const QString suffix = info.suffix().toLower();
    if (suffix == QLatin1String("so") || suffix == QLatin1String("dylib") || suffix == QLatin1String("dll") ||
        info.fileName().contains(QLatin1String(".so.")))
    {
        return SuBuildArtifactKind::SharedLibrary;
    }
    if (suffix == QLatin1String("a") || suffix == QLatin1String("lib") || suffix == QLatin1String("o") ||
        suffix == QLatin1String("obj") || suffix == QLatin1String("pdb"))
    {
        return SuBuildArtifactKind::Other;
    }
    return SuBuildArtifactScanner::isNativeExecutable(info.absoluteFilePath()) ? SuBuildArtifactKind::Executable :
                                                                                 SuBuildArtifactKind::Other;
}

} // namespace

QCW_PLUGIN_IMPLEMENT(SuCppMakeBuildSystem, "gusu.SuCppMakeBuildSystem")

QString SuCppMakeBuildSystem::buildSystemId() const
{
    return QStringLiteral("make");
}

SuBuildSystemDescriptor SuCppMakeBuildSystem::descriptor() const
{
    SuBuildSystemDescriptor descriptor;
    descriptor.id = QStringLiteral("make");
    descriptor.displayName = tr("Make");
    descriptor.defaultToolchainId = QStringLiteral("cpp");
    descriptor.hasConfigureStep = false;

    SuBuildToolSpec make;
    make.id = QStringLiteral("make");
    make.label = tr("Make executable:");
    make.executableNames = { QStringLiteral("make"), QStringLiteral("gmake") };
    make.environmentVariable = QStringLiteral("MAKE");
    make.required = true;

    SuBuildToolSpec bear;
    bear.id = QStringLiteral("bear");
    bear.label = tr("Bear executable:");
    bear.description = tr("Optional tool used to generate compile_commands.json.");
    bear.executableNames = { QStringLiteral("bear") };
    bear.environmentVariable = QStringLiteral("BEAR");
    bear.required = false;

    SuBuildSettingField parallelJobs;
    parallelJobs.key = QStringLiteral("parallelJobs");
    parallelJobs.label = tr("Parallel jobs:");
    parallelJobs.toolTip = tr("0 leaves make's default (one job); passed as make -j.");
    parallelJobs.kind = SuBuildSettingKind::Integer;
    parallelJobs.defaultValue = 0;

    SuBuildSettingField buildArguments;
    buildArguments.key = QStringLiteral("buildArguments");
    buildArguments.label = tr("Extra build arguments:");
    buildArguments.toolTip = tr("Extra arguments appended to the make invocation (for example -k).");
    buildArguments.kind = SuBuildSettingKind::StringList;

    SuBuildSettingField defaultToolchain;
    defaultToolchain.key = QStringLiteral("defaultToolchain");
    defaultToolchain.label = tr("Default tool chain:");
    defaultToolchain.toolTip = tr("Sets CC/CXX from the selected C/C++ tool chain. Empty uses the Makefile's "
                                  "own compiler.");
    defaultToolchain.kind = SuBuildSettingKind::ToolchainChoice;
    defaultToolchain.toolchainProviderId = QStringLiteral("cpp");

    SuBuildSettingField makefile;
    makefile.key = QStringLiteral("makefile");
    makefile.label = tr("Makefile:");
    makefile.toolTip = tr("Optional -f file; a relative path resolves against the project directory. "
                          "Empty uses GNUmakefile, Makefile or makefile.");
    makefile.kind = SuBuildSettingKind::Text;

    SuBuildSettingField exportCompileCommands;
    exportCompileCommands.key = QStringLiteral("exportCompileCommands");
    exportCompileCommands.label = tr("Generate compile_commands.json on Configure (bear -- make)");
    exportCompileCommands.toolTip =
        tr("An explicit Configure runs `bear -- make` with the Build arguments, which performs a real build. "
           "Build/Rebuild never repeat this step. Requires the Bear executable.");
    exportCompileCommands.kind = SuBuildSettingKind::Boolean;
    exportCompileCommands.defaultValue = false;

    SuBuildSettingField buildTypeVariable;
    buildTypeVariable.key = QStringLiteral("buildTypeVariable");
    buildTypeVariable.label = tr("Build type variable:");
    buildTypeVariable.toolTip = tr("Passed to make as NAME=<Debug|Release>; default BUILD_TYPE. "
                                   "Empty disables it. The Makefile decides how to map it.");
    buildTypeVariable.kind = SuBuildSettingKind::Text;
    buildTypeVariable.defaultValue = QStringLiteral("BUILD_TYPE");

    SuBuildSettingField bearArguments;
    bearArguments.key = QStringLiteral("bearArguments");
    bearArguments.label = tr("Extra Bear arguments:");
    bearArguments.toolTip = tr("Arguments passed to bear before `--`, for example --append or "
                               "--output=build/compile_commands.json.");
    bearArguments.kind = SuBuildSettingKind::StringList;

    descriptor.tools = { make, bear };
    descriptor.options = { parallelJobs, buildArguments,        defaultToolchain,
                           makefile,     buildTypeVariable,     exportCompileCommands,
                           bearArguments };
    descriptor.toolchainPreview = toolchainPreview;
    return descriptor;
}

void SuCppMakeBuildSystem::doRegisterContributions()
{
    const SuBuildSystemDescriptor systemDescriptor = descriptor();
    SuBuildSettingsPage::Descriptor pageDescriptor { QStringLiteral("cpp/build/systems/make"),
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
        if (!creator || creator->buildSystemId() != QStringLiteral("make"))
        {
            return nullptr;
        }
        return new SuBuildSettingsPage { pageDescriptor, project, parent };
    });

    SuProjectPreferences::registerPage(QStringLiteral("cpp/build/systems/make/steps"),
                                       [this](SuProject* project, QWidget* parent) -> QcwPreferencesPage*
    {
        auto* creator = pluginManager->getPluginT<SuProjectCreator>(project->type());
        if (!creator || creator->buildSystemId() != QStringLiteral("make"))
        {
            return nullptr;
        }
        return new SuBuildStepsPage { QStringLiteral("cpp/build/systems/make/steps"), project, parent };
    });
}

QString SuCppMakeBuildSystem::defaultBuildDirectory(const QString& projectDirectory,
                                                   const QString& configurationId) const
{
    // Generated Make projects are out-of-tree: each configuration has its own build/<id>/
    // Makefile and sources.mk. classic IDE-style existing projects use Debug/Release, and a
    // hand-written project with a root Makefile stays in the project directory.
    return configurationBuildDirectory(projectDirectory, configurationId);
}

bool SuCppMakeBuildSystem::validate(const SuBuildRequest& request, QString* error) const
{
    if (error)
    {
        error->clear();
    }

    const bool exportCompileCommands =
        request.configuration.options.value(QStringLiteral("exportCompileCommands"), false).toBool();
    if (request.action != SuBuildAction::Configure || !exportCompileCommands)
    {
        return true;
    }

    if (request.tools.value(QStringLiteral("bear")).isEmpty())
    {
        if (error)
        {
            *error = tr("The Bear executable was not found. Set it in the Make preferences page, or turn off "
                        "compile_commands.json generation.");
        }
        return false;
    }
    return true;
}

QList<SuBuildCommand> SuCppMakeBuildSystem::configureCommands(const SuBuildRequest& request) const
{
    const bool exportCompileCommands =
        request.configuration.options.value(QStringLiteral("exportCompileCommands"), false).toBool();
    // Bear has to run the build to observe compiler invocations. Restrict it to an explicit
    // Configure so Build/Rebuild do not compile twice.
    if (request.action != SuBuildAction::Configure || !exportCompileCommands)
    {
        return {};
    }

    const SuBuildCommand make = makeCommand(request, makeBuildArguments(request));
    SuBuildCommand bear;
    bear.program = request.tools.value(QStringLiteral("bear"), QStringLiteral("bear"));
    bear.arguments = request.configuration.options.value(QStringLiteral("bearArguments")).toStringList();
    bear.arguments << QStringLiteral("--") << make.program << make.arguments;
    bear.workingDirectory = make.workingDirectory;
    bear.environment = make.environment;
    return { bear };
}

QList<SuBuildCommand> SuCppMakeBuildSystem::buildCommands(const SuBuildRequest& request) const
{
    return { makeCommand(request, makeBuildArguments(request)) };
}

QList<SuBuildCommand> SuCppMakeBuildSystem::cleanCommands(const SuBuildRequest& request) const
{
    const SuMakefile makefile { makefileFor(request) };
    if (!makefile.isValid() || !makefile.hasTarget(QStringLiteral("clean")))
    {
        return {};
    }

    QStringList arguments;
    if (!configuredMakefile(request).isEmpty())
    {
        arguments << QStringLiteral("-f") << makefileFor(request);
    }
    arguments << QStringLiteral("clean");
    return { makeCommand(request, arguments) };
}

QList<SuBuildCommand> SuCppMakeBuildSystem::installCommands(const SuBuildRequest& request) const
{
    const SuMakefile makefile { makefileFor(request) };
    if (!makefile.isValid() || !makefile.hasTarget(QStringLiteral("install")))
    {
        return {};
    }

    QStringList arguments;
    if (!configuredMakefile(request).isEmpty())
    {
        arguments << QStringLiteral("-f") << makefileFor(request);
    }
    arguments << QStringLiteral("install");
    return { makeCommand(request, arguments) };
}

bool SuCppMakeBuildSystem::isConfigured(const SuBuildRequest& request) const
{
    return QFileInfo { makefileFor(request) }.isFile();
}

QList<SuBuildArtifact> SuCppMakeBuildSystem::artifacts(const SuBuildRequest& request) const
{
    QList<SuBuildArtifact> result;
    const QString workingDirectory = workingDirectoryFor(request);
    if (workingDirectory.isEmpty())
    {
        return result;
    }

    QSet<QString> seen;
    const auto append = [&](const QString& candidate)
    {
        if (candidate.trimmed().isEmpty())
        {
            return;
        }

        const QFileInfo raw { candidate };
        const QFileInfo info { raw.isAbsolute() ? raw.absoluteFilePath() :
                                                  QDir { workingDirectory }.absoluteFilePath(candidate) };
        if (!info.isFile() || !info.isExecutable())
        {
            return;
        }
        const SuBuildArtifactKind kind = kindForFile(info);
        if (kind == SuBuildArtifactKind::Other)
        {
            return;
        }

        const QString key = canonicalPath(info.absoluteFilePath());
        if (seen.contains(key))
        {
            return;
        }
        seen.insert(key);

        SuBuildArtifact artifact;
        artifact.projectName = request.projectName;
        artifact.targetName = info.completeBaseName();
        artifact.path = info.absoluteFilePath();
        artifact.configurationId = request.configuration.id;
        artifact.configurationLabel =
            request.configuration.displayName.isEmpty() ?
                SuBuildArtifact::configurationLabelFor(request.configuration.id, request.configuration.buildType) :
                request.configuration.displayName;
        artifact.buildType = request.configuration.buildType;
        artifact.buildDirectory = request.configuration.buildDirectory;
        artifact.kind = kind;
        artifact.size = info.size();
        artifact.modifiedAt = info.lastModified().toUTC();
        artifact.discovery = QStringLiteral("makefile");
        result.append(artifact);
    };

    const SuMakefile makefile { makefileFor(request) };
    for (const QString& candidate : makefile.outputCandidates())
    {
        append(candidate);
    }

    // The generated skeleton and many hand-written Makefiles put the final binary in the
    // project/build root without a TARGET variable the reader can resolve. A non-recursive scan
    // finds those without descending into source subdirectories.
    const QFileInfoList entries =
        QDir { workingDirectory }.entryInfoList(QDir::Files | QDir::NoDotAndDotDot, QDir::Name);
    for (const QFileInfo& entry : entries)
    {
        append(entry.absoluteFilePath());
    }

    append(request.projectName);
    append(request.projectName + QStringLiteral(".exe"));
    return result;
}

QList<SuBuildTarget> SuCppMakeBuildSystem::targets(const SuBuildRequest& request) const
{
    QList<SuBuildTarget> result;
    const SuMakefile makefile { makefileFor(request) };
    for (const QString& name : makefile.targets())
    {
        SuBuildTarget target;
        target.name = name;
        target.description = tr("Make target");
        target.kind = QStringLiteral("make-target");
        result.append(target);
    }
    return result;
}

std::unique_ptr<SuBuildDiagnosticParser>
SuCppMakeBuildSystem::createDiagnosticParser(const SuBuildRequest& request) const
{
    return std::make_unique<SuMakeOutputParser>(request.projectDirectory);
}

QT_END_NAMESPACE
