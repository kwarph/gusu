// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuCppMesonBuildSystem.h"

#include "PluginInfo.h"
#include "SuMesonIntrospect.h"
#include "SuMesonOutputParser.h"
#include "SuBuildSettingsPage.h"
#include "SuBuildStepsPage.h"
#include "SuProject.h"
#include "SuProjectCreator.h"
#include "SuProjectPreferences.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>

#include <QcwPluginManager.h>
#include <QcwPreferencesManager.h>

QT_BEGIN_NAMESPACE

namespace
{

/**
 * The compiler-related environment Meson reads. An explicit configuration environment wins;
 * the selected tool chain only fills variables the user did not set. Sysroot/target flags are
 * appended to CFLAGS/CXXFLAGS instead of replacing them, so project/default flags survive.
 */
void applyCompilerEnvironment(const SuBuildRequest& request, QMap<QString, QString>* environment)
{
    const QString cCompiler = request.tools.value(QStringLiteral("cc"));
    if (!cCompiler.isEmpty() && !environment->contains(QStringLiteral("CC")))
    {
        environment->insert(QStringLiteral("CC"), cCompiler);
    }

    const QString cppCompiler = request.tools.value(QStringLiteral("c++"));
    if (!cppCompiler.isEmpty() && !environment->contains(QStringLiteral("CXX")))
    {
        environment->insert(QStringLiteral("CXX"), cppCompiler);
    }

    const QString sysroot = request.toolchainOptions.value(QStringLiteral("sysroot")).toString();
    const QString target = request.toolchainOptions.value(QStringLiteral("target")).toString();
    QStringList flags;
    if (!sysroot.isEmpty())
    {
        flags << QStringLiteral("--sysroot=%1").arg(sysroot);
    }
    if (!target.isEmpty())
    {
        flags << QStringLiteral("--target=%1").arg(target);
    }
    if (flags.isEmpty())
    {
        return;
    }

    const auto append = [&flags](QMap<QString, QString>* map, const QString& key)
    {
        QString value = map->value(key);
        if (!value.isEmpty())
        {
            value += QLatin1Char(' ');
        }
        value += flags.join(QLatin1Char(' '));
        map->insert(key, value);
    };
    append(environment, QStringLiteral("CFLAGS"));
    append(environment, QStringLiteral("CXXFLAGS"));
}

SuBuildCommand command(const SuBuildRequest& request, const QStringList& arguments)
{
    SuBuildCommand command;
    command.program = request.tools.value(QStringLiteral("meson"), QStringLiteral("meson"));
    command.arguments = arguments;
    command.workingDirectory = request.projectDirectory;
    command.environment = request.configuration.environment;
    applyCompilerEnvironment(request, &command.environment);
    return command;
}

/// Maps the product-level build type to the Meson `--buildtype` value.
QString mesonBuildType(const QString& buildType)
{
    const QString value = buildType.trimmed().toLower();
    if (value.isEmpty())
    {
        return QStringLiteral("debug");
    }
    if (value == QLatin1String("relwithdebinfo"))
    {
        return QStringLiteral("debugoptimized");
    }
    if (value == QLatin1String("minsizerel"))
    {
        return QStringLiteral("minsize");
    }
    return value;
}

/// A configured compiler may be a bare command name (`clang`); compare the resolved paths.
QString canonicalExecutable(const QString& value)
{
    const QString trimmed = value.trimmed();
    if (trimmed.isEmpty())
    {
        return {};
    }

    QFileInfo info { trimmed };
    if (!info.isAbsolute())
    {
        const QString onPath = QStandardPaths::findExecutable(trimmed);
        if (!onPath.isEmpty())
        {
            info = QFileInfo { onPath };
        }
    }

    const QString canonical = info.canonicalFilePath();
    return canonical.isEmpty() ? info.absoluteFilePath() : canonical;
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

    QStringList flags;
    if (!entry.sysroot.isEmpty())
    {
        flags << QStringLiteral("--sysroot=%1").arg(entry.sysroot);
    }
    if (!entry.targetTriple.isEmpty())
    {
        flags << QStringLiteral("--target=%1").arg(entry.targetTriple);
    }
    if (!flags.isEmpty())
    {
        lines << QStringLiteral("CFLAGS=%1").arg(flags.join(QLatin1Char(' ')));
    }
    return lines;
}

} // namespace

QCW_PLUGIN_IMPLEMENT(SuCppMesonBuildSystem, "gusu.SuCppMesonBuildSystem")

QString SuCppMesonBuildSystem::buildSystemId() const
{
    return QStringLiteral("meson");
}

SuBuildSystemDescriptor SuCppMesonBuildSystem::descriptor() const
{
    SuBuildSystemDescriptor descriptor;
    descriptor.id = QStringLiteral("meson");
    descriptor.displayName = tr("Meson");
    descriptor.defaultToolchainId = QStringLiteral("cpp");
    descriptor.hasConfigureStep = true;

    SuBuildToolSpec meson;
    meson.id = QStringLiteral("meson");
    meson.label = tr("Meson executable:");
    meson.executableNames = { QStringLiteral("meson") };
    meson.environmentVariable = QStringLiteral("MESON");
    meson.required = true;

    SuBuildToolSpec ninja;
    ninja.id = QStringLiteral("ninja");
    ninja.label = tr("Ninja executable:");
    ninja.executableNames = { QStringLiteral("ninja") };
    ninja.environmentVariable = QStringLiteral("NINJA");
    ninja.required = false;

    SuBuildSettingField parallelJobs;
    parallelJobs.key = QStringLiteral("parallelJobs");
    parallelJobs.label = tr("Parallel jobs:");
    parallelJobs.toolTip = tr("0 lets Meson choose; passed as meson compile --jobs.");
    parallelJobs.kind = SuBuildSettingKind::Integer;
    parallelJobs.defaultValue = 0;

    SuBuildSettingField buildArguments;
    buildArguments.key = QStringLiteral("buildArguments");
    buildArguments.label = tr("Extra build arguments:");
    buildArguments.toolTip = tr("Extra arguments passed to meson compile after the targets (for example -v).");
    buildArguments.kind = SuBuildSettingKind::StringList;

    SuBuildSettingField defaultToolchain;
    defaultToolchain.key = QStringLiteral("defaultToolchain");
    defaultToolchain.label = tr("Default tool chain:");
    defaultToolchain.toolTip = tr("Sets CC/CXX from the selected C/C++ tool chain. Empty lets Meson detect "
                                  "the compilers.");
    defaultToolchain.kind = SuBuildSettingKind::ToolchainChoice;
    defaultToolchain.toolchainProviderId = QStringLiteral("cpp");

    SuBuildSettingField backend;
    backend.key = QStringLiteral("backend");
    backend.label = tr("Backend:");
    backend.toolTip = tr("Meson --backend passed to a fresh setup. Empty uses Meson's default (Ninja).");
    backend.kind = SuBuildSettingKind::Choice;
    backend.choices = { QString {}, QStringLiteral("ninja") };
    backend.editable = true;

    SuBuildSettingField defaultLibrary;
    defaultLibrary.key = QStringLiteral("defaultLibrary");
    defaultLibrary.label = tr("Default library type:");
    defaultLibrary.toolTip = tr("Meson --default-library for library() targets.");
    defaultLibrary.kind = SuBuildSettingKind::Choice;
    defaultLibrary.choices = { QString {}, QStringLiteral("shared"), QStringLiteral("static"), QStringLiteral("both") };

    SuBuildSettingField werror;
    werror.key = QStringLiteral("werror");
    werror.label = tr("Treat warnings as errors");
    werror.toolTip = tr("Passes --werror to meson setup.");
    werror.kind = SuBuildSettingKind::Boolean;
    werror.defaultValue = false;

    SuBuildSettingField wrapMode;
    wrapMode.key = QStringLiteral("wrapMode");
    wrapMode.label = tr("Wrap mode:");
    wrapMode.toolTip = tr("Meson --wrap-mode for subprojects.");
    wrapMode.kind = SuBuildSettingKind::Choice;
    wrapMode.choices = { QString {},
                         QStringLiteral("default"),
                         QStringLiteral("nofallback"),
                         QStringLiteral("nodownload"),
                         QStringLiteral("forcefallback"),
                         QStringLiteral("nopromote") };

    SuBuildSettingField nativeFile;
    nativeFile.key = QStringLiteral("nativeFile");
    nativeFile.label = tr("Native file:");
    nativeFile.toolTip = tr("Meson --native-file, for overriding the native machine/compilers.");
    nativeFile.kind = SuBuildSettingKind::Text;

    SuBuildSettingField crossFile;
    crossFile.key = QStringLiteral("crossFile");
    crossFile.label = tr("Cross file:");
    crossFile.toolTip = tr("Meson --cross-file for cross builds.");
    crossFile.kind = SuBuildSettingKind::Text;

    SuBuildSettingField configureArguments;
    configureArguments.key = QStringLiteral("configureArguments");
    configureArguments.label = tr("Extra configure arguments:");
    configureArguments.toolTip = tr("Additional arguments appended to the meson setup command.");
    configureArguments.kind = SuBuildSettingKind::StringList;

    descriptor.tools = { meson, ninja };
    descriptor.options = { parallelJobs, buildArguments, defaultToolchain, backend,   defaultLibrary,
                           werror,       wrapMode,       nativeFile,       crossFile, configureArguments };
    descriptor.toolchainPreview = toolchainPreview;
    return descriptor;
}

void SuCppMesonBuildSystem::doRegisterContributions()
{
    const SuBuildSystemDescriptor systemDescriptor = descriptor();
    SuBuildSettingsPage::Descriptor pageDescriptor { QStringLiteral("cpp/build/systems/meson"),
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
        if (!creator || creator->buildSystemId() != QStringLiteral("meson"))
        {
            return nullptr;
        }
        return new SuBuildSettingsPage { pageDescriptor, project, parent };
    });

    SuProjectPreferences::registerPage(QStringLiteral("cpp/build/systems/meson/steps"),
                                       [this](SuProject* project, QWidget* parent) -> QcwPreferencesPage*
    {
        auto* creator = pluginManager->getPluginT<SuProjectCreator>(project->type());
        if (!creator || creator->buildSystemId() != QStringLiteral("meson"))
        {
            return nullptr;
        }
        return new SuBuildStepsPage { QStringLiteral("cpp/build/systems/meson/steps"), project, parent };
    });
}

bool SuCppMesonBuildSystem::invalidateConfiguration(const SuBuildRequest& request, QString* reason)
{
    if (reason)
    {
        reason->clear();
    }

    const QString buildDirectory = request.configuration.buildDirectory;
    if (buildDirectory.isEmpty() || !isConfigured(request))
    {
        return false;
    }

    QStringList changes;

    const QMap<QString, QString> configured = SuMesonIntrospect::hostCompilers(buildDirectory);
    const auto compareCompiler = [&](const QString& language, const QString& toolId, const QString& label)
    {
        const QString wanted = request.tools.value(toolId);
        const QString cached = configured.value(language);
        if (wanted.isEmpty() || cached.isEmpty())
        {
            return;
        }
        if (canonicalExecutable(cached) != canonicalExecutable(wanted))
        {
            changes.append(tr("%1 '%2' -> '%3'").arg(label, cached, wanted));
        }
    };
    compareCompiler(QStringLiteral("c"), QStringLiteral("cc"), tr("C compiler"));
    compareCompiler(QStringLiteral("cpp"), QStringLiteral("c++"), tr("C++ compiler"));

    // The backend is baked into the build directory; a ninja build tree is recognizable by
    // build.ninja. reconfigure cannot switch backends.
    const QString backend = request.configuration.options.value(QStringLiteral("backend")).toString();
    if (!backend.isEmpty())
    {
        const bool configuredNinja =
            QFileInfo { QDir { buildDirectory }.filePath(QStringLiteral("build.ninja")) }.isFile();
        if ((backend == QLatin1String("ninja")) != configuredNinja)
        {
            changes.append(tr("backend '%1'").arg(backend));
        }
    }

    if (changes.isEmpty())
    {
        return false;
    }

    // Remove only Meson's own state, never the build directory itself: a user may configure the
    // project directory as the build directory, and deleting it recursively would delete sources.
    const QStringList statePaths { QStringLiteral("meson-private"), QStringLiteral("meson-info"),
                                   QStringLiteral("meson-logs"),    QStringLiteral("meson-uninstalled"),
                                   QStringLiteral("build.ninja"),   QStringLiteral(".ninja_deps"),
                                   QStringLiteral(".ninja_log"),    QStringLiteral("compile_commands.json") };
    for (const QString& name : statePaths)
    {
        const QString path = QDir { buildDirectory }.filePath(name);
        const QFileInfo info { path };
        if (info.isDir())
        {
            QDir { path }.removeRecursively();
        }
        else if (info.isFile())
        {
            QFile::remove(path);
        }
    }

    const QString coredata = QDir { buildDirectory }.filePath(QStringLiteral("meson-private/coredata.dat"));
    if (QFileInfo::exists(coredata))
    {
        if (reason)
        {
            *reason = tr("The Meson configuration state could not be cleared: %1").arg(coredata);
        }
        return false;
    }

    if (reason)
    {
        *reason = tr("Build configuration changed (%1); the Meson configuration state was cleared and will be "
                     "regenerated.")
                      .arg(changes.join(QStringLiteral("; ")));
    }
    return true;
}

QList<SuBuildCommand> SuCppMesonBuildSystem::configureCommands(const SuBuildRequest& request) const
{
    const bool configured = isConfigured(request);
    QStringList arguments { QStringLiteral("setup") };
    if (configured)
    {
        arguments << QStringLiteral("--reconfigure");
    }

    const auto option = [&request](const QString& key)
    {
        return request.configuration.options.value(key).toString();
    };

    arguments << QStringLiteral("--buildtype") << mesonBuildType(request.configuration.buildType);

    const QString backend = option(QStringLiteral("backend"));
    if (!backend.isEmpty() && !configured)
    {
        arguments << QStringLiteral("--backend") << backend;
    }
    const QString defaultLibrary = option(QStringLiteral("defaultLibrary"));
    if (!defaultLibrary.isEmpty())
    {
        arguments << QStringLiteral("--default-library") << defaultLibrary;
    }
    if (request.configuration.options.value(QStringLiteral("werror"), false).toBool())
    {
        arguments << QStringLiteral("--werror");
    }
    const QString wrapMode = option(QStringLiteral("wrapMode"));
    if (!wrapMode.isEmpty())
    {
        arguments << QStringLiteral("--wrap-mode") << wrapMode;
    }
    const QString nativeFile = option(QStringLiteral("nativeFile"));
    if (!nativeFile.isEmpty())
    {
        arguments << QStringLiteral("--native-file") << nativeFile;
    }
    const QString crossFile = option(QStringLiteral("crossFile"));
    if (!crossFile.isEmpty())
    {
        arguments << QStringLiteral("--cross-file") << crossFile;
    }

    arguments << request.configuration.buildDirectory << request.projectDirectory;
    arguments << request.configuration.options.value(QStringLiteral("configureArguments")).toStringList();
    return { command(request, arguments) };
}

QList<SuBuildCommand> SuCppMesonBuildSystem::buildCommands(const SuBuildRequest& request) const
{
    QStringList arguments { QStringLiteral("compile"), QStringLiteral("-C"), request.configuration.buildDirectory };
    if (request.configuration.parallelJobs > 0)
    {
        arguments << QStringLiteral("--jobs") << QString::number(request.configuration.parallelJobs);
    }
    arguments << request.configuration.targets;
    arguments << request.configuration.buildArguments;
    return { command(request, arguments) };
}

QList<SuBuildCommand> SuCppMesonBuildSystem::cleanCommands(const SuBuildRequest& request) const
{
    return { command(request, { QStringLiteral("compile"), QStringLiteral("-C"), request.configuration.buildDirectory,
                                QStringLiteral("--clean") }) };
}

QList<SuBuildCommand> SuCppMesonBuildSystem::installCommands(const SuBuildRequest& request) const
{
    // --no-rebuild keeps Install at install-only, like cmake --install: the build must already
    // have succeeded, and Install does not silently compile more targets.
    return { command(request, { QStringLiteral("install"), QStringLiteral("-C"), request.configuration.buildDirectory,
                                QStringLiteral("--no-rebuild") }) };
}

bool SuCppMesonBuildSystem::isConfigured(const SuBuildRequest& request) const
{
    if (request.configuration.buildDirectory.isEmpty())
    {
        return false;
    }
    return QFileInfo { QDir { request.configuration.buildDirectory }.filePath(
                           QStringLiteral("meson-private/coredata.dat")) }
        .isFile();
}

QList<SuBuildArtifact> SuCppMesonBuildSystem::artifacts(const SuBuildRequest& request) const
{
    return SuMesonIntrospect::artifacts(request);
}

QHash<QString, QStringList> SuCppMesonBuildSystem::testExecutables(const SuBuildRequest& request) const
{
    return SuMesonIntrospect::testExecutables(request.configuration.buildDirectory);
}

QList<SuBuildTarget> SuCppMesonBuildSystem::targets(const SuBuildRequest& request) const
{
    return SuMesonIntrospect::targets(request);
}

std::unique_ptr<SuBuildDiagnosticParser>
SuCppMesonBuildSystem::createDiagnosticParser(const SuBuildRequest& request) const
{
    return std::make_unique<SuMesonOutputParser>(request.projectDirectory);
}

QT_END_NAMESPACE
