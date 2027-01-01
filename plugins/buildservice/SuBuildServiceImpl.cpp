// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuBuildServiceImpl.h"

#include "SuBuildSettings.h"
#include "SuBuildSteps.h"
#include "SuCompilerStore.h"
#include "SuInterpreterStore.h"
#include "SuToolDiscovery.h"
#include "SuToolchainProvider.h"

#include "SuBuildArtifactScanner.h"
#include "SuBuildOutputParser.h"
#include "SuProcessRunner.h"
#include "SuBuildSystem.h"
#include "SuEditor.h"
#include "SuEditorService.h"
#include "SuProject.h"
#include "SuProjectCreator.h"
#include "SuProjectManager.h"
#include "SuServices.h"
#include "SuTextEncoding.h"

#include <QcwPluginManager.h>

#include <QDir>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QSettings>
#include <QSet>
#include <QUuid>

#include <QtConcurrent>
#include <QFutureWatcher>

#include <memory>

QT_BEGIN_NAMESPACE

namespace
{

QString normalizedConfigurationId(const QString& value)
{
    QString id = value.trimmed().toLower();
    for (QChar& character : id)
    {
        if (!character.isLetterOrNumber() && character != QLatin1Char('-') && character != QLatin1Char('_'))
        {
            character = QLatin1Char('_');
        }
    }

    if (id.isEmpty() || id == QLatin1String(".") || id == QLatin1String(".."))
    {
        return QStringLiteral("debug");
    }
    return id;
}

QString buildTypeForConfigurationId(const QString& id)
{
    if (id == QLatin1String("debug"))
    {
        return QStringLiteral("Debug");
    }
    if (id == QLatin1String("release"))
    {
        return QStringLiteral("Release");
    }
    if (id == QLatin1String("relwithdebinfo"))
    {
        return QStringLiteral("RelWithDebInfo");
    }
    if (id == QLatin1String("minsizerel"))
    {
        return QStringLiteral("MinSizeRel");
    }
    return QStringLiteral("Debug");
}

QString defaultBuildDirectory(const SuProject* project, const QString& configurationId)
{
    return QDir { project->location() }.filePath(QStringLiteral("build/%1").arg(configurationId));
}

/// The adapter may prefer a source-tree build (plain Make); an empty answer keeps the core
/// `<project>/build/<configuration-id>` default.
QString defaultBuildDirectoryFor(const SuProject* project, const QString& configurationId, SuBuildSystem* buildSystem)
{
    const QString adapterDefault =
        buildSystem ? buildSystem->defaultBuildDirectory(project->location(), configurationId) : QString {};
    return adapterDefault.isEmpty() ? defaultBuildDirectory(project, configurationId) : adapterDefault;
}

QString canonicalArtifactPath(const QString& path)
{
    const QFileInfo info { path };
    const QString canonical = info.canonicalFilePath();
    return canonical.isEmpty() ? info.absoluteFilePath() : canonical;
}

} // namespace

class SuBuildServiceImplPrivate
{
public:
    struct Job
    {
        QString buildId;
        QString projectName;
        QString projectDirectory;
        /// The resolved request, kept for post-run checks that need the adapter and tools.
        SuBuildRequest request;
        SuBuildConfiguration configuration;
        SuBuildAction action { SuBuildAction::Build };
        SuBuildState state { SuBuildState::Idle };
        struct QueuedCommand
        {
            SuBuildCommand command;
            SuBuildPhase phase { SuBuildPhase::Building };
            /// False for user Build Steps: their output is not compiler output.
            bool parseDiagnostics { true };
            /// Non-empty for user steps; used in failure messages.
            QString stepName;
        };
        QList<QueuedCommand> commands;
        int commandIndex { 0 };
        /// Number of enabled System configure steps in this job. A Configure postcondition
        /// only applies when at least one of them ran; user steps may not create a build tree.
        int systemConfigureCommands { 0 };
        std::unique_ptr<SuBuildDiagnosticParser> parser;
        SuTextStreamDecoder stdoutDecoder { SuTextEncoding::toolEncoding() };
        SuTextStreamDecoder stderrDecoder { SuTextEncoding::toolEncoding() };
        QElapsedTimer timer;
        qint64 sequence { 0 };
        bool canceled { false };
    };

    explicit SuBuildServiceImplPrivate(SuBuildServiceImpl* interface) :
        owner { interface }
    {
    }

    SuBuildServiceImpl* owner { nullptr };
    std::unique_ptr<Job> job;
    SuProcessRunner* runner { nullptr };
    QHash<QString, QList<SuBuildArtifact>> artifacts;
    QHash<QString, quint64> artifactGeneration;

    SuProject* projectFor(const QString& name) const
    {
        return projectManager->getByName(name);
    }

    SuBuildSystem* buildSystemFor(const QString& id) const
    {
        for (QcwPlugin* plugin : pluginManager->getPluginsByCategory(QString(SuBuildSystem::Category)))
        {
            auto* system = qobject_cast<SuBuildSystem*>(plugin);
            if (system && system->buildSystemId() == id)
            {
                return system;
            }
        }
        return nullptr;
    }

    void emitState(SuBuildState state)
    {
        if (!job)
        {
            return;
        }

        job->state = state;
        emit owner->stateChanged(job->projectName, job->buildId, state);
    }

    void emitOutput(SuBuildStream stream, SuBuildPhase phase, const QString& text)
    {
        if (!job || text.isEmpty())
        {
            return;
        }

        SuBuildOutput output;
        output.buildId = job->buildId;
        output.projectName = job->projectName;
        output.phase = phase;
        output.stream = stream;
        output.text = text;
        output.sequence = ++job->sequence;
        output.timestamp = QDateTime::currentDateTimeUtc();
        emit owner->output(output);
    }

    void finish(bool success, bool canceled, int exitCode, const QString& message)
    {
        if (!job)
        {
            return;
        }

        SuBuildResult result;
        result.buildId = job->buildId;
        result.projectName = job->projectName;
        result.success = success;
        result.canceled = canceled;
        result.exitCode = exitCode;
        result.message = message;
        result.durationMs = job->timer.isValid() ? job->timer.elapsed() : 0;

        const QString projectName = job->projectName;
        const QString buildId = job->buildId;
        job.reset();
        emit owner->stateChanged(projectName, buildId,
                                 canceled ? SuBuildState::Canceled :
                                 success  ? SuBuildState::Succeeded :
                                            SuBuildState::Failed);
        emit owner->finished(result);

        // A successful or failed build may still have produced or removed artifacts. Refresh
        // the snapshot off the GUI thread; consumers keep the old one until it arrives.
        owner->refreshArtifacts(projectName);
    }

    bool runNextCommand();
};

namespace
{

/// Actions that read the project's build files or sources must see the editors' saved text:
/// configure reads CMakeLists.txt and the generator inputs, Build/Rebuild/Install read the
/// sources. Saving is harmless when an action does not need a buffer, so only Clean skips it.
bool savesProjectBuffers(SuBuildAction action)
{
    return action != SuBuildAction::Clean;
}

/// Writes every modified editor under the project root before a build starts. Saving is direct
/// (no dialog): a failure aborts the build instead of compiling text the user cannot see, and the
/// first failing path is part of the error.
bool saveProjectBuffers(SuProject* project, QString* error)
{
    auto* editors = SuServices::get<SuEditorService>();
    if (!editors || !project)
    {
        return true;
    }

    QStringList failures;
    for (SuEditor* editor : editors->editorsUnder(project->location()))
    {
        if (!editor || !editor->isModified())
        {
            continue;
        }

        QString saveError;
        if (!editor->saveDocument(&saveError))
        {
            const QString path = editor->filePath();
            failures.append(saveError.isEmpty() ? path : QStringLiteral("%1: %2").arg(path, saveError));
        }
    }

    if (failures.isEmpty())
    {
        return true;
    }

    if (error)
    {
        *error = SuBuildServiceImpl::tr("The project files could not be saved before building:\n%1")
                     .arg(failures.join(QLatin1Char('\n')));
    }
    return false;
}

QString phaseName(SuBuildPhase phase)
{
    switch (phase)
    {
    case SuBuildPhase::Preparing:
        return QStringLiteral("Preparing");
    case SuBuildPhase::Configuring:
        return QStringLiteral("Configuring");
    case SuBuildPhase::Building:
        return QStringLiteral("Building");
    case SuBuildPhase::Cleaning:
        return QStringLiteral("Cleaning");
    case SuBuildPhase::Installing:
        return QStringLiteral("Installing");
    }
    return {};
}

} // namespace

bool SuBuildServiceImplPrivate::runNextCommand()
{
    if (!job || job->canceled)
    {
        return false;
    }

    if (job->commandIndex >= job->commands.size())
    {
        finish(true, false, 0, SuBuildServiceImpl::tr("Build finished."));
        return true;
    }

    const auto& entry = job->commands.at(job->commandIndex);
    const SuBuildCommand& command = entry.command;
    const SuBuildPhase phase = entry.phase;

    emitState(phase == SuBuildPhase::Configuring ? SuBuildState::Configuring :
              phase == SuBuildPhase::Cleaning    ? SuBuildState::Cleaning :
              phase == SuBuildPhase::Installing  ? SuBuildState::Installing :
                                                   SuBuildState::Building);

    emitOutput(SuBuildStream::System, phase,
               QStringLiteral("$ %1 %2\n").arg(command.program, command.arguments.join(QLatin1Char { ' ' })));

    const QString buildId = job->buildId;
    QString startError;

    SuProcessRunner::Command processCommand;
    processCommand.program = command.program;
    processCommand.arguments = command.arguments;
    processCommand.workingDirectory = command.workingDirectory;
    processCommand.environment = command.environment;
    processCommand.processKind = SuProcessKind::Build;
    const auto actionName = [](SuBuildAction value)
    {
        switch (value)
        {
        case SuBuildAction::Configure:
            return SuBuildServiceImpl::tr("Configure");
        case SuBuildAction::Rebuild:
            return SuBuildServiceImpl::tr("Rebuild");
        case SuBuildAction::Clean:
            return SuBuildServiceImpl::tr("Clean");
        case SuBuildAction::Install:
            return SuBuildServiceImpl::tr("Install");
        case SuBuildAction::Build:
            break;
        }
        return SuBuildServiceImpl::tr("Build");
    };
    processCommand.processLabel = SuBuildServiceImpl::tr("%1 — %2").arg(actionName(job->action), job->projectName);

    const bool started = runner->start(processCommand,
                                       [this, buildId](SuProcessRunner::Channel channel, const QByteArray& data)
    {
        if (!job || job->buildId != buildId)
        {
            return;
        }

        const SuBuildStream stream =
            channel == SuProcessRunner::Channel::Stdout ? SuBuildStream::Stdout : SuBuildStream::Stderr;
        const QString text = channel == SuProcessRunner::Channel::Stdout ? job->stdoutDecoder.decode(data) :
                                                                           job->stderrDecoder.decode(data);
        const auto& current = job->commands.at(job->commandIndex);
        emitOutput(stream, current.phase, text);
        if (!current.parseDiagnostics)
        {
            // A user step prints whatever it wants; the compiler parser would turn a grep hit
            // or a tool summary into a Problems entry.
            return;
        }
        for (SuBuildDiagnostic diagnostic : job->parser->consume(stream, current.phase, data))
        {
            diagnostic.buildId = job->buildId;
            diagnostic.projectName = job->projectName;
            emit owner->diagnostic(diagnostic);
        }
    }, [this, buildId](const SuProcessRunner::Result& result)
    {
        if (!job || job->buildId != buildId)
        {
            return;
        }

        if (job->canceled)
        {
            finish(false, true, result.exitCode, SuBuildServiceImpl::tr("Build canceled."));
            return;
        }

        const auto& current = job->commands.at(job->commandIndex);

        if (result.status == SuProcessRunner::Status::FailedToStart)
        {
            finish(false, false, -1,
                   current.stepName.isEmpty() ?
                       SuBuildServiceImpl::tr("The build process could not be started.") :
                       SuBuildServiceImpl::tr("Build step '%1' could not be started.").arg(current.stepName));
            return;
        }

        if (result.status == SuProcessRunner::Status::Crash || result.exitCode != 0)
        {
            if (!current.stepName.isEmpty())
            {
                finish(false, false, result.exitCode,
                       SuBuildServiceImpl::tr("Build step '%1' failed.").arg(current.stepName));
            }
            else
            {
                finish(false, false, result.exitCode,
                       SuBuildServiceImpl::tr("%1 failed.").arg(phaseName(current.phase)));
            }
            return;
        }

        ++job->commandIndex;

        // A configure command that exits successfully can still have failed to produce a build
        // tree: some tool wrappers launch the real program in the background and return 0
        // without forwarding output or the child's status. Check the postcondition at the end
        // of the configure phase so Configure does not report success and Build does not run
        // against a half-written directory. User steps do not have this contract.
        if (current.phase == SuBuildPhase::Configuring && job->systemConfigureCommands > 0)
        {
            const bool configureContinues =
                job->commandIndex < job->commands.size() &&
                job->commands.at(job->commandIndex).phase == SuBuildPhase::Configuring;
            if (!configureContinues)
            {
                SuBuildSystem* buildSystem = buildSystemFor(job->request.configuration.buildSystemId);
                if (buildSystem && buildSystem->descriptor().hasConfigureStep &&
                    !buildSystem->isConfigured(job->request))
                {
                    const QString message = SuBuildServiceImpl::tr(
                        "The configure step finished but the build directory is not usable: %1. "
                        "The %2 tools may be wrappers that return success without running the real program; "
                        "check the tool paths in the build settings.")
                                                .arg(QDir::toNativeSeparators(job->configuration.buildDirectory),
                                                     buildSystem->descriptor().displayName);
                    emitOutput(SuBuildStream::System, SuBuildPhase::Configuring, message + QLatin1Char('\n'));
                    finish(false, false, -1, message);
                    return;
                }
            }
        }

        runNextCommand();
    }, &startError);
    if (!started)
    {
        finish(false, false, -1, startError);
        return false;
    }

    return true;
}

SuBuildServiceImpl::SuBuildServiceImpl(QObject* parent) :
    SuBuildService { parent }, impl { new SuBuildServiceImplPrivate { this } }
{
    impl->runner = new SuProcessRunner { this };
}

SuBuildServiceImpl::~SuBuildServiceImpl()
{
    if (impl->runner)
    {
        impl->runner->terminate();
    }
    delete impl;
}

void SuBuildServiceImpl::stop()
{
    if (impl->job)
    {
        cancel(impl->job->buildId);
    }
}

QString SuBuildServiceImpl::activeConfigurationId(const QString& projectName) const
{
    SuProject* project = projectManager->getByName(projectName);
    if (!project)
    {
        return {};
    }

    QString active = project->settingValue(QStringLiteral("build/activeConfiguration")).toString();
    if (active.trimmed().isEmpty())
    {
        const QString configuredType = project->settingValue(QStringLiteral("build/buildType")).toString();
        active = configuredType.trimmed().isEmpty() ? QStringLiteral("debug") : configuredType;
    }
    return normalizedConfigurationId(active);
}

QStringList SuBuildServiceImpl::configurationIds(const QString& projectName) const
{
    QStringList ids;
    const auto add = [&ids](const QString& value)
    {
        const QString id = normalizedConfigurationId(value);
        if (!id.isEmpty() && !ids.contains(id))
        {
            ids.append(id);
        }
    };

    add(activeConfigurationId(projectName));
    add(QStringLiteral("debug"));
    add(QStringLiteral("release"));

    SuProject* project = projectManager->getByName(projectName);
    if (!project)
    {
        return ids;
    }

    // Configurations explicitly declared in the project settings.
    const QSettings settings = project->settingsProvider()();
    const QString prefix = QStringLiteral("build/configuration/");
    for (const QString& key : settings.allKeys())
    {
        if (!key.startsWith(prefix))
        {
            continue;
        }
        const QString rest = key.mid(prefix.size());
        const int slash = rest.indexOf(QLatin1Char('/'));
        if (slash > 0)
        {
            add(rest.left(slash));
        }
    }

    // Existing build directories that were never written into the project settings. This is
    // what makes a build tree from an older checkout visible without scanning the disk.
    const QDir buildRoot { project->location() + QStringLiteral("/build") };
    const QFileInfoList directories = buildRoot.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    for (const QFileInfo& directory : directories)
    {
        const QString name = directory.fileName();
        if (name.startsWith(QLatin1Char('.')) || name == QLatin1String("CMakeFiles") ||
            name == QLatin1String("Testing") || name == QLatin1String("CMakeTmp") ||
            name == QLatin1String("CMakeScratch"))
        {
            continue;
        }
        const QDir path { directory.absoluteFilePath() };
        const bool configured = QFileInfo { path.filePath(QStringLiteral("CMakeCache.txt")) }.isFile() ||
                                QFileInfo { path.filePath(QStringLiteral("build.ninja")) }.isFile() ||
                                QFileInfo { path.filePath(QStringLiteral("Makefile")) }.isFile() ||
                                QFileInfo { path.filePath(QStringLiteral("CMakeFiles")) }.isDir() ||
                                QFileInfo { path.filePath(QStringLiteral("meson-private/coredata.dat")) }.isFile();
        if (configured)
        {
            add(directory.fileName());
        }
    }

    return ids;
}

SuBuildRequest SuBuildServiceImpl::resolveRequest(const QString& projectName,
                                                  const QString& configurationId,
                                                  SuBuildAction action,
                                                  QString* error) const
{
    const auto fail = [error](const QString& message)
    {
        if (error)
        {
            *error = message;
        }
        return SuBuildRequest {};
    };

    SuProject* project = projectManager->getByName(projectName);
    if (!project)
    {
        return fail(tr("The project does not exist: %1").arg(projectName));
    }

    auto* creator = pluginManager->getPluginT<SuProjectCreator>(project->type());
    const QString buildSystemId = creator ? creator->buildSystemId() : QString {};
    if (buildSystemId.isEmpty())
    {
        return fail(tr("The project type has no build system: %1").arg(project->type()));
    }

    const QString id = normalizedConfigurationId(configurationId);
    const QString configurationPrefix = QStringLiteral("build/configuration/%1/").arg(id);
    const QString fallbackType = buildTypeForConfigurationId(id);

    SuBuildRequest request;
    request.projectName = project->name();
    request.projectDirectory = project->location();
    request.action = action;
    request.configuration.id = id;
    request.configuration.buildSystemId = buildSystemId;

    SuBuildSystem* buildSystem = impl->buildSystemFor(buildSystemId);
    const QString defaultDirectory = defaultBuildDirectoryFor(project, id, buildSystem);

    const QString buildDirectory =
        project->settingValue(configurationPrefix + QStringLiteral("buildDirectory")).toString();
    if (!buildDirectory.isEmpty())
    {
        request.configuration.buildDirectory = buildDirectory;
    }
    else if (id == activeConfigurationId(projectName))
    {
        // The global build-directory override belongs to the active configuration. Other
        // configurations keep their own default directory instead of scanning the active one
        // a second time.
        request.configuration.buildDirectory =
            project->settingValue(QStringLiteral("build/buildDirectory"), defaultDirectory).toString();
    }
    else
    {
        request.configuration.buildDirectory = defaultDirectory;
    }

    request.configuration.buildType =
        project
            ->settingValue(configurationPrefix + QStringLiteral("buildType"),
                           project->settingValue(QStringLiteral("build/buildType"), fallbackType))
            .toString();
    request.configuration.displayName = SuBuildArtifact::configurationLabelFor(id, request.configuration.buildType);
    const QString defaultToolchainId = creator ? creator->toolchainProviderId() : QString {};
    const QString configuredToolchainId =
        project
            ->settingValue(configurationPrefix + QStringLiteral("toolchain"),
                           project->settingValue(QStringLiteral("build/toolchain"), defaultToolchainId))
            .toString();
    request.configuration.toolchainId = configuredToolchainId.isEmpty() ? defaultToolchainId : configuredToolchainId;
    request.configuration.targets = project
                                        ->settingValue(configurationPrefix + QStringLiteral("targets"),
                                                       project->settingValue(QStringLiteral("build/targets")))
                                        .toStringList();

    // Build Steps resolve through the same chain as the other configuration fields (project
    // global `build/steps`, then `build/configuration/<id>/steps`). Without any stored value the
    // configuration keeps the default single System step, so existing projects build unchanged.
    const QVariant configuredSteps = SuBuildSettings::value(project, id, QStringLiteral("steps"), {});
    request.configuration.steps =
        configuredSteps.isValid() ? suBuildStepsFromJson(configuredSteps.toString()) : suDefaultBuildSteps();

    if (buildSystem)
    {
        request.configuration.options = SuBuildSettings::options(project, QStringLiteral("build/%1").arg(buildSystemId),
                                                                 buildSystem->descriptor().options);
    }
    // Parallel jobs and extra build arguments are build-system fields now: they resolve with
    // the other options (project `build/<id>/<key>`, else the workspace value, else the
    // descriptor default).
    request.configuration.parallelJobs = qMax(
        0, request.configuration.options.value(QStringLiteral("parallelJobs"), SuBuildSettings::defaultParallelJobs())
               .toInt());
    request.configuration.buildArguments =
        request.configuration.options.value(QStringLiteral("buildArguments"), SuBuildSettings::defaultBuildArguments())
            .toStringList();

    const auto findToolchainProvider = [this](const QString& id) -> SuToolchainProvider*
    {
        if (id.isEmpty())
        {
            return nullptr;
        }
        for (QcwPlugin* plugin : pluginManager->getPluginsByCategory(QString(SuToolchainProvider::Category)))
        {
            auto* provider = qobject_cast<SuToolchainProvider*>(plugin);
            if (provider && provider->descriptor().id == id)
            {
                return provider;
            }
        }
        return nullptr;
    };

    SuToolchainProvider* toolchainProvider = findToolchainProvider(request.configuration.toolchainId);
    if (!toolchainProvider && !defaultToolchainId.isEmpty() && defaultToolchainId != request.configuration.toolchainId)
    {
        // Migrate a stale stored toolchain id (for example an old compiler id) to the project
        // type's declared provider.
        request.configuration.toolchainId = defaultToolchainId;
        toolchainProvider = findToolchainProvider(defaultToolchainId);
    }

    if (toolchainProvider)
    {
        request.toolchainOptions =
            SuBuildSettings::options(project, QStringLiteral("toolchain/%1").arg(request.configuration.toolchainId),
                                     toolchainProvider->descriptor().options);
    }

    const auto resolveTools = [&](const QList<SuBuildToolSpec>& specs, bool discoverMissing)
    {
        for (const SuBuildToolSpec& spec : specs)
        {
            QString path = SuBuildSettings::toolPath(project, spec.id);
            if (path.isEmpty() && discoverMissing)
            {
                const QList<SuToolCandidate> candidates = SuToolDiscovery::discover(spec);
                if (!candidates.isEmpty())
                {
                    path = candidates.first().path;
                }
            }
            if (!path.isEmpty())
            {
                request.tools.insert(spec.id, path);
            }
        }
    };
    if (buildSystem)
    {
        resolveTools(buildSystem->descriptor().tools, true);
    }
    if (toolchainProvider)
    {
        // An empty compiler setting means "let the native build system auto-detect"; only an
        // explicit path is forwarded.
        resolveTools(toolchainProvider->descriptor().tools, false);
    }

    // A selected compiler tool chain overrides the provider's per-tool paths and the legacy
    // toolchainFile/sysroot/target options. The build systems read the same request fields as
    // before, so the CMake/Cargo argument generation stays in one place.
    if (buildSystem)
    {
        const QString entryId = request.configuration.options.value(QStringLiteral("defaultToolchain")).toString();
        const QString providerId =
            toolchainProvider ? toolchainProvider->descriptor().id : buildSystem->descriptor().defaultToolchainId;
        if (toolchainProvider && toolchainProvider->descriptor().entriesAreInterpreters)
        {
            const SuInterpreterEntry interpreter = SuInterpreterStore::entry(providerId, entryId);
            if (interpreter.isValid())
            {
                // Interpreted language (Python first): the selected entry supplies the runtime
                // under the provider id, which is also the build adapter's tool id.
                request.tools.insert(providerId, interpreter.executable);
                request.toolchainOptions.insert(QStringLiteral("interpreter"), interpreter.executable);
                request.toolchainOptions.insert(QStringLiteral("interpreterKind"), interpreter.kind);
                request.toolchainOptions.insert(QStringLiteral("environmentPath"), interpreter.environmentPath);
                request.toolchainOptions.insert(QStringLiteral("baseInterpreter"), interpreter.baseExecutable);
                request.toolchainOptions.insert(QStringLiteral("interpreterVersion"), interpreter.version);
            }
        }
        else
        {
            const SuCompilerEntry entry = SuCompilerStore::entry(buildSystem->descriptor().defaultToolchainId, entryId);
            if (entry.isValid())
            {
                if (!entry.toolchainName.isEmpty())
                {
                    // Rust: the entry is a rustup toolchain; Cargo reads rustc and RUSTUP_TOOLCHAIN.
                    request.tools.insert(QStringLiteral("rustc"), entry.cxxCompiler);
                    request.toolchainOptions.insert(QStringLiteral("toolchain"), entry.toolchainName);
                }
                else
                {
                    if (!entry.cCompiler.isEmpty())
                    {
                        request.tools.insert(QStringLiteral("cc"), entry.cCompiler);
                    }
                    if (!entry.cxxCompiler.isEmpty())
                    {
                        request.tools.insert(QStringLiteral("c++"), entry.cxxCompiler);
                    }
                }
                request.toolchainOptions.insert(QStringLiteral("toolchainFile"), entry.toolchainFile);
                request.toolchainOptions.insert(QStringLiteral("sysroot"), entry.sysroot);
                request.toolchainOptions.insert(QStringLiteral("target"), entry.targetTriple);
            }
        }
    }

    if (QDir::isRelativePath(request.configuration.buildDirectory))
    {
        request.configuration.buildDirectory =
            QDir { project->location() }.absoluteFilePath(request.configuration.buildDirectory);
    }

    if (error)
    {
        error->clear();
    }
    return request;
}

SuBuildRequest
SuBuildServiceImpl::requestForProject(const QString& projectName, SuBuildAction action, QString* error) const
{
    return resolveRequest(projectName, activeConfigurationId(projectName), action, error);
}

SuBuildRequest SuBuildServiceImpl::requestForProject(const QString& projectName,
                                                     const QString& configurationId,
                                                     SuBuildAction action,
                                                     QString* error) const
{
    const QString id = configurationId.trimmed().isEmpty() ? activeConfigurationId(projectName) : configurationId;
    return resolveRequest(projectName, id, action, error);
}

QList<SuBuildConfiguration> SuBuildServiceImpl::configurationsForProject(const QString& projectName,
                                                                         QString* error) const
{
    const auto fail = [error](const QString& message)
    {
        if (error)
        {
            *error = message;
        }
        return QList<SuBuildConfiguration> {};
    };

    if (!projectManager->getByName(projectName))
    {
        return fail(tr("The project does not exist: %1").arg(projectName));
    }

    QList<SuBuildConfiguration> configurations;
    QString firstError;
    for (const QString& id : configurationIds(projectName))
    {
        QString resolutionError;
        const SuBuildRequest request = resolveRequest(projectName, id, SuBuildAction::Build, &resolutionError);
        if (!resolutionError.isEmpty())
        {
            if (firstError.isEmpty())
            {
                firstError = resolutionError;
            }
            continue;
        }
        configurations.append(request.configuration);
    }

    if (configurations.isEmpty())
    {
        return fail(firstError.isEmpty() ? tr("The project has no usable build configuration.") : firstError);
    }

    if (error)
    {
        error->clear();
    }
    return configurations;
}

QList<SuBuildArtifact> SuBuildServiceImpl::artifactsForProject(const QString& projectName) const
{
    return impl->artifacts.value(projectName);
}

void SuBuildServiceImpl::refreshArtifacts(const QString& projectName)
{
    if (projectName.isEmpty())
    {
        for (SuProject* project : projectManager->allProjects())
        {
            if (project && project->isOpened())
            {
                refreshArtifacts(project->name());
            }
        }
        return;
    }

    SuProject* project = projectManager->getByName(projectName);
    if (!project)
    {
        // The project was removed; drop the snapshot so every consumer sees the removal.
        ++impl->artifactGeneration[projectName];
        impl->artifacts.remove(projectName);
        emit artifactsChanged(projectName, {});
        return;
    }

    QString configurationError;
    const QList<SuBuildConfiguration> configurations = configurationsForProject(projectName, &configurationError);
    if (configurations.isEmpty())
    {
        emit artifactRefreshFailed(projectName, configurationError);
        return;
    }

    SuBuildSystem* buildSystem = nullptr;
    for (const SuBuildConfiguration& configuration : configurations)
    {
        buildSystem = impl->buildSystemFor(configuration.buildSystemId);
        if (buildSystem)
        {
            break;
        }
    }
    if (!buildSystem)
    {
        emit artifactRefreshFailed(projectName, tr("The project has no build-system adapter."));
        return;
    }

    struct ArtifactPlan
    {
        SuBuildRequest request;
    };

    QList<ArtifactPlan> plans;
    for (const SuBuildConfiguration& configuration : configurations)
    {
        QString resolutionError;
        SuBuildRequest request = resolveRequest(projectName, configuration.id, SuBuildAction::Build, &resolutionError);
        if (!resolutionError.isEmpty())
        {
            continue;
        }

        ArtifactPlan plan;
        plan.request = request;
        plans.append(plan);
    }

    if (plans.isEmpty())
    {
        emit artifactsChanged(projectName, {});
        return;
    }

    const quint64 generation = ++impl->artifactGeneration[projectName];
    auto* watcher = new QFutureWatcher<QList<SuBuildArtifact>> { this };
    connect(watcher, &QFutureWatcherBase::finished, this, [this, watcher, projectName, generation]()
    {
        const QList<SuBuildArtifact> artifacts = watcher->result();
        watcher->deleteLater();
        if (impl->artifactGeneration.value(projectName) != generation)
        {
            return;
        }
        impl->artifacts.insert(projectName, artifacts);
        emit artifactsChanged(projectName, artifacts);
    });

    watcher->setFuture(QtConcurrent::run([plans, buildSystem]()
    {
        QList<SuBuildArtifact> artifacts;
        QSet<QString> seen;
        const bool authoritativeArtifacts = buildSystem->artifactsAreAuthoritative();
        for (const ArtifactPlan& plan : plans)
        {
            // Adapter discovery can be expensive: CMake's File API, for example, parses one JSON
            // file per target, which for a large test-heavy tree is hundreds of files. It reads
            // only the request and files on disk, so keep it on the worker side with the fallback
            // scanner rather than blocking window restore on the GUI thread.
            QList<SuBuildArtifact> found = buildSystem->artifacts(plan.request);
            if (found.isEmpty() && !authoritativeArtifacts)
            {
                QString scanError;
                found = SuBuildArtifactScanner::scan(plan.request, &scanError);
            }
            const QHash<QString, QStringList> tests = buildSystem->testExecutables(plan.request);

            for (SuBuildArtifact& artifact : found)
            {
                artifact.projectName = plan.request.projectName;
                artifact.buildDirectory = plan.request.configuration.buildDirectory;

                const QString key = canonicalArtifactPath(artifact.path);
                const auto test = tests.constFind(key);
                if (test != tests.constEnd())
                {
                    artifact.isTest = true;
                    artifact.testNames = test.value();
                }

                const QString dedupeKey = artifact.configurationId + QLatin1Char('\n') + key;
                if (seen.contains(dedupeKey))
                {
                    continue;
                }
                seen.insert(dedupeKey);
                artifacts.append(artifact);
            }
        }

        SuBuildArtifactScanner::sort(artifacts);
        return artifacts;
    }));
}

bool SuBuildServiceImpl::build(const SuBuildRequest& request, QString* error)
{
    // Preflight failures never create a job, so they would otherwise leave the Build console
    // on the previous build's output. Carry the project name into fail() and publish the
    // reason there; the caller still gets the same message through @p error.
    QString projectName = request.projectName;
    const auto fail = [this, error, &projectName](const QString& message)
    {
        if (error)
        {
            *error = message;
        }
        emit errorOccurred(projectName, message);
        return false;
    };

    SuProject* project = impl->projectFor(request.projectName);
    if (!project)
    {
        return fail(tr("The project does not exist: %1").arg(request.projectName));
    }
    projectName = project->name();

    // The build engine owns one active process job for the whole workspace. A second request
    // used to cancel the running job, so starting a build for project B silently killed the
    // build of project A. Reject it instead; the caller gets the same message through error()
    // and errorOccurred() and the active build continues untouched. A queue is a later feature;
    // this policy is the explicit "prevent" half of the issue.
    if (impl->job)
    {
        return fail(tr("A build is already running for %1. Stop it or wait for it to finish before starting another.")
                        .arg(impl->job->projectName));
    }

    // Save before the job starts: compilation has to read the same text the editors show, and a
    // failed save must not leave a started build behind. The setting can turn this off for
    // read-only/bulk builds, at the cost of possibly compiling stale text.
    if (savesProjectBuffers(request.action) && SuBuildSettings::saveBeforeBuild(project) &&
        !saveProjectBuffers(project, error))
    {
        return fail(error && !error->isEmpty() ? *error : tr("The project files could not be saved before building."));
    }

    SuBuildRequest resolved = request;
    if (resolved.projectDirectory.isEmpty())
    {
        resolved.projectDirectory = project->location();
    }

    auto* creator = pluginManager->getPluginT<SuProjectCreator>(project->type());
    if (resolved.configuration.buildSystemId.isEmpty() && creator)
    {
        resolved.configuration.buildSystemId = creator->buildSystemId();
    }
    if (resolved.configuration.buildSystemId.isEmpty())
    {
        return fail(tr("The project has no build-system adapter."));
    }
    SuBuildSystem* buildSystem = impl->buildSystemFor(resolved.configuration.buildSystemId);
    if (!buildSystem)
    {
        return fail(tr("The build-system adapter '%1' is not loaded.").arg(resolved.configuration.buildSystemId));
    }
    if (resolved.configuration.buildDirectory.isEmpty())
    {
        resolved.configuration.buildDirectory =
            defaultBuildDirectoryFor(project, normalizedConfigurationId(resolved.configuration.id), buildSystem);
    }
    if (QDir::isRelativePath(resolved.configuration.buildDirectory))
    {
        resolved.configuration.buildDirectory =
            QDir { resolved.projectDirectory }.absoluteFilePath(resolved.configuration.buildDirectory);
    }

    for (const SuBuildToolSpec& spec : buildSystem->descriptor().tools)
    {
        const QString path = resolved.tools.value(spec.id);
        if (path.isEmpty())
        {
            if (spec.required)
            {
                return fail(tr("The build tool '%1' was not found. Set its path in the %2 preferences page.")
                                .arg(spec.label, buildSystem->descriptor().displayName));
            }
            continue;
        }
        if (!QFileInfo { path }.isExecutable())
        {
            return fail(tr("The build tool '%1' is not executable: %2").arg(spec.id, path));
        }
    }
    for (auto it = resolved.tools.cbegin(); it != resolved.tools.cend(); ++it)
    {
        if (!QFileInfo { it.value() }.isExecutable())
        {
            return fail(tr("The configured tool '%1' is not executable: %2").arg(it.key(), it.value()));
        }
    }
    SuToolchainProvider* toolchainProvider = nullptr;
    if (!resolved.configuration.toolchainId.isEmpty())
    {
        for (QcwPlugin* plugin : pluginManager->getPluginsByCategory(QString(SuToolchainProvider::Category)))
        {
            auto* provider = qobject_cast<SuToolchainProvider*>(plugin);
            if (provider && provider->descriptor().id == resolved.configuration.toolchainId)
            {
                toolchainProvider = provider;
                break;
            }
        }
    }
    if (toolchainProvider)
    {
        for (const SuBuildToolSpec& spec : toolchainProvider->descriptor().tools)
        {
            if (spec.required && resolved.tools.value(spec.id).isEmpty())
            {
                return fail(tr("The toolchain tool '%1' was not found. Set it in the %2 preferences page.")
                                .arg(spec.label, toolchainProvider->descriptor().displayName));
            }
        }
        QString validationError;
        if (!toolchainProvider->validate(resolved.toolchainOptions, &validationError) && !validationError.isEmpty())
        {
            return fail(validationError);
        }
    }

    // Adapter validation runs last: it may depend on the resolved tools/toolchain, and a failure
    // must not create a job or touch the previous build tree.
    QString buildValidationError;
    if (!buildSystem->validate(resolved, &buildValidationError))
    {
        return fail(
            buildValidationError.isEmpty() ?
                tr("The build request is not valid for the %1 adapter.").arg(buildSystem->descriptor().displayName) :
                buildValidationError);
    }

    // A generator/compiler change cannot reuse an existing CMake cache; the adapter clears it
    // here and the normal configure command below regenerates it.
    QString invalidationNote;
    const bool willConfigure = resolved.action == SuBuildAction::Build || resolved.action == SuBuildAction::Configure ||
                               resolved.action == SuBuildAction::Rebuild;
    if (willConfigure)
    {
        QString invalidationReason;
        if (buildSystem->invalidateConfiguration(resolved, &invalidationReason) && !invalidationReason.isEmpty())
        {
            invalidationNote = invalidationReason;
        }
    }

    auto job = std::make_unique<SuBuildServiceImplPrivate::Job>();
    job->buildId = resolved.buildId.isEmpty() ? QUuid::createUuid().toString(QUuid::WithoutBraces) : resolved.buildId;
    job->projectName = project->name();
    job->projectDirectory = resolved.projectDirectory;
    job->request = resolved;
    job->configuration = resolved.configuration;
    job->action = resolved.action;
    job->parser = buildSystem->createDiagnosticParser(resolved);
    if (!job->parser)
    {
        job->parser = std::make_unique<SuBuildOutputParser>(resolved.projectDirectory);
    }
    job->timer.start();

    const bool configured = buildSystem->isConfigured(resolved);
    if (resolved.action == SuBuildAction::Clean && !configured)
    {
        impl->job = std::move(job);
        impl->emitState(SuBuildState::Preparing);
        impl->emitOutput(SuBuildStream::System, SuBuildPhase::Preparing,
                         SuBuildServiceImpl::tr("Nothing to clean; the build directory is not configured.\n"));
        impl->finish(true, false, 0, SuBuildServiceImpl::tr("Nothing to clean."));
        if (error)
        {
            error->clear();
        }
        return true;
    }

    // Cargo creates its target directory itself and writes CACHEDIR.TAG there; pre-creating it
    // would make Cargo treat it as a foreign directory and reject `cargo clean`.
    if (buildSystem->serviceCreatesBuildDirectory() && !QDir {}.mkpath(resolved.configuration.buildDirectory))
    {
        return fail(tr("The build directory could not be created: %1").arg(resolved.configuration.buildDirectory));
    }

    const QFileInfo buildDirectoryInfo { resolved.configuration.buildDirectory };
    if (buildSystem->serviceCreatesBuildDirectory() &&
        (!buildDirectoryInfo.isDir() || !buildDirectoryInfo.isWritable()))
    {
        return fail(tr("The build directory is not writable: %1").arg(resolved.configuration.buildDirectory));
    }

    QString prepareError;
    if (!buildSystem->prepareBuildDirectory(resolved, &prepareError))
    {
        return fail(prepareError.isEmpty() ? tr("The build directory could not be prepared.") : prepareError);
    }

    const QList<SuBuildCommand> configure = buildSystem->configureCommands(resolved);
    const QList<SuBuildCommand> build = buildSystem->buildCommands(resolved);
    const QList<SuBuildCommand> clean = buildSystem->cleanCommands(resolved);
    const QList<SuBuildCommand> install = buildSystem->installCommands(resolved);

    // Which step lists this action runs. Build runs configure first; Rebuild cleans first when
    // the build tree exists; Configure/Clean/Install run their own list only. A list that runs
    // and is empty falls back to its default (one System step), so a hand-written [] cannot
    // silently skip a phase; disabling the System step is the supported way to skip it.
    const bool runConfigureSteps = resolved.action == SuBuildAction::Configure ||
                                   resolved.action == SuBuildAction::Build || resolved.action == SuBuildAction::Rebuild;
    const bool runBuildSteps = resolved.action == SuBuildAction::Build || resolved.action == SuBuildAction::Rebuild;
    const bool runCleanSteps =
        resolved.action == SuBuildAction::Clean || (resolved.action == SuBuildAction::Rebuild && configured);
    const bool runInstallSteps = resolved.action == SuBuildAction::Install;

    SuBuildSteps steps = resolved.configuration.steps;
    QString stepError;
    const auto prepareList = [&](QList<SuBuildStep>& list, bool runs, const QString& label) -> bool
    {
        if (!runs)
        {
            return true;
        }
        if (list.isEmpty())
        {
            list = suDefaultBuildSteps().build;
        }
        for (const SuBuildStep& step : list)
        {
            if (step.enabled && step.kind == SuBuildStepKind::Command && step.program.trimmed().isEmpty())
            {
                stepError =
                    tr("%1 step '%2' has no command.").arg(label, step.name.isEmpty() ? tr("(unnamed)") : step.name);
                return false;
            }
        }
        return true;
    };
    if (!prepareList(steps.configure, runConfigureSteps, tr("Configure")) ||
        !prepareList(steps.build, runBuildSteps, tr("Build")) ||
        !prepareList(steps.clean, runCleanSteps, tr("Clean")) ||
        !prepareList(steps.install, runInstallSteps, tr("Install")))
    {
        return fail(stepError);
    }

    // One entry per step: a System step expands to the build system's command(s) for this
    // phase, a Command step is a user process. Configure, build, clean and install therefore
    // share one mechanism instead of a hard-coded command sequence.
    const auto appendSteps =
        [&](const QList<SuBuildStep>& stepList, const QList<SuBuildCommand>& systemCommands, SuBuildPhase phase)
    {
        for (const SuBuildStep& step : stepList)
        {
            if (!step.enabled)
            {
                continue;
            }
            if (step.kind == SuBuildStepKind::System)
            {
                for (const SuBuildCommand& command : systemCommands)
                {
                    job->commands.append({ command, phase, true, {} });
                    if (phase == SuBuildPhase::Configuring)
                    {
                        ++job->systemConfigureCommands;
                    }
                }
                continue;
            }
            SuBuildCommand stepCommand;
            stepCommand.program = step.program;
            stepCommand.arguments = step.arguments;
            stepCommand.workingDirectory =
                step.workingDirectory.isEmpty() ? resolved.projectDirectory : step.workingDirectory;
            stepCommand.environment = step.environment;
            job->commands.append({ stepCommand, phase, false, step.name.isEmpty() ? step.program : step.name });
        }
    };

    switch (resolved.action)
    {
    case SuBuildAction::Configure:
        appendSteps(steps.configure, configure, SuBuildPhase::Configuring);
        break;
    case SuBuildAction::Build:
        appendSteps(steps.configure, configure, SuBuildPhase::Configuring);
        appendSteps(steps.build, build, SuBuildPhase::Building);
        break;
    case SuBuildAction::Rebuild:
        if (configured)
        {
            appendSteps(steps.clean, clean, SuBuildPhase::Cleaning);
        }
        appendSteps(steps.configure, configure, SuBuildPhase::Configuring);
        appendSteps(steps.build, build, SuBuildPhase::Building);
        break;
    case SuBuildAction::Clean:
        appendSteps(steps.clean, clean, SuBuildPhase::Cleaning);
        break;
    case SuBuildAction::Install:
        appendSteps(steps.install, install, SuBuildPhase::Installing);
        break;
    }

    if (job->commands.isEmpty() && !buildSystem->descriptor().hasBuildStep)
    {
        // Interpreted projects (Python first) have no compile phase. The Build menu actions are
        // still visible, so they finish successfully with an explanation instead of failing.
        QString message;
        switch (resolved.action)
        {
        case SuBuildAction::Configure:
            message = tr("Nothing to configure.");
            break;
        case SuBuildAction::Clean:
            message = tr("Nothing to clean.");
            break;
        case SuBuildAction::Install:
            message = tr("Nothing to install.");
            break;
        case SuBuildAction::Build:
        case SuBuildAction::Rebuild:
            message = tr("Nothing to build.");
            break;
        }
        impl->job = std::move(job);
        impl->emitState(SuBuildState::Preparing);
        impl->emitOutput(SuBuildStream::System, SuBuildPhase::Preparing, message + QLatin1Char('\n'));
        impl->finish(true, false, 0, message);
        if (error)
        {
            error->clear();
        }
        return true;
    }

    if (job->commands.isEmpty() && resolved.action == SuBuildAction::Configure &&
        !buildSystem->descriptor().hasConfigureStep)
    {
        // Make/Cargo have no configure step. Configure is still a visible generic Build-menu
        // action, so it finishes successfully with an explanation instead of looking like a
        // broken build. Any user Configure step would have made the command list non-empty and
        // runs normally.
        impl->job = std::move(job);
        impl->emitState(SuBuildState::Preparing);
        impl->emitOutput(SuBuildStream::System, SuBuildPhase::Preparing,
                         tr("This build system has no configure step.\n"));
        impl->finish(true, false, 0, tr("Nothing to configure."));
        if (error)
        {
            error->clear();
        }
        return true;
    }

    if (job->commands.isEmpty())
    {
        return fail(tr("No build command is configured for this action."));
    }

    impl->job = std::move(job);
    impl->emitState(SuBuildState::Preparing);
    if (!invalidationNote.isEmpty())
    {
        impl->emitOutput(SuBuildStream::System, SuBuildPhase::Preparing, invalidationNote + QLatin1Char('\n'));
    }
    if (!impl->runNextCommand())
    {
        return fail(tr("The build could not start."));
    }

    if (error)
    {
        error->clear();
    }
    return true;
}

QStringList SuBuildServiceImpl::buildCommandPreview(const QString& projectName,
                                                    const QString& configurationId,
                                                    SuBuildAction action,
                                                    QString* error) const
{
    const SuBuildRequest request = resolveRequest(projectName, configurationId, action, error);
    if (request.projectName.isEmpty())
    {
        return {};
    }
    SuBuildSystem* buildSystem = impl->buildSystemFor(request.configuration.buildSystemId);
    if (!buildSystem)
    {
        return {};
    }

    QList<SuBuildCommand> commands;
    switch (action)
    {
    case SuBuildAction::Configure:
        commands = buildSystem->configureCommands(request);
        break;
    case SuBuildAction::Build:
    case SuBuildAction::Rebuild:
        commands = buildSystem->buildCommands(request);
        break;
    case SuBuildAction::Install:
        commands = buildSystem->installCommands(request);
        break;
    case SuBuildAction::Clean:
        commands = buildSystem->cleanCommands(request);
        break;
    }

    QStringList lines;
    for (const SuBuildCommand& command : commands)
    {
        lines.append(command.arguments.isEmpty() ?
                         command.program :
                         QStringLiteral("%1 %2").arg(command.program, command.arguments.join(QLatin1Char { ' ' })));
    }
    return lines;
}

void SuBuildServiceImpl::cancel(const QString& buildId)
{
    if (!impl->job || (!buildId.isEmpty() && impl->job->buildId != buildId))
    {
        return;
    }

    impl->job->canceled = true;
    if (impl->runner->isRunning())
    {
        impl->runner->terminate();
    }
    else
    {
        impl->finish(false, true, 0, tr("Build canceled."));
    }
}

SuBuildState SuBuildServiceImpl::stateForProject(const QString& projectName) const
{
    if (impl->job && impl->job->projectName == projectName)
    {
        return impl->job->state;
    }
    return SuBuildState::Idle;
}

QT_END_NAMESPACE
