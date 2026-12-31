// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <QDateTime>
#include <QMap>
#include <QMetaType>
#include <QString>
#include <QStringList>
#include <QVariantMap>

QT_BEGIN_NAMESPACE

enum class SuBuildAction
{
    Configure,
    Build,
    Rebuild,
    Clean,
    Install
};

enum class SuBuildState
{
    Idle,
    Queued,
    Preparing,
    Configuring,
    Building,
    Cleaning,
    Installing,
    Succeeded,
    Failed,
    Canceled
};

enum class SuBuildPhase
{
    Preparing,
    Configuring,
    Building,
    Cleaning,
    Installing
};

enum class SuBuildStream
{
    Stdout,
    Stderr,
    System
};

enum class SuBuildSeverity
{
    Info,
    Note,
    Warning,
    Error
};

/**
 * @enum SuBuildStepKind
 * @brief What one entry of a build configuration's step list runs.
 */
enum class SuBuildStepKind
{
    /// The build system's own build command, kept at this position in the list.
    System,
    /// A user command; common IDEs call this a "Custom Process Step".
    Command
};

/**
 * @struct SuBuildStep
 * @brief One ordered entry of a configuration's Build Steps.
 *
 * @details The list is edited per build configuration (the reference IDE's Build Steps) and stored in
 * the project settings under `build/configuration/<id>/steps`. A Command step runs without a
 * shell: @c arguments go verbatim, an empty @c workingDirectory means the project directory,
 * and @c environment overrides single variables of the build environment. A step's output goes
 * to the Build console only, never through the build system's diagnostic parser.
 */
struct SuBuildStep
{
    SuBuildStepKind kind { SuBuildStepKind::Command };
    bool enabled { true };
    /// Display label; an empty name falls back to the program name ("Build" for a System step).
    QString name;
    QString program;
    QStringList arguments;
    QString workingDirectory;
    QMap<QString, QString> environment;
};

/**
 * @struct SuBuildSteps
 * @brief The ordered step lists of one configuration, one per build action.
 *
 * @details Configure, Build, Install and Clean each own a list; the build system's command for
 * that action is the System entry. The Build action runs the configure list first, and Rebuild
 * runs the clean list before it when the build tree exists.
 */
struct SuBuildSteps
{
    QList<SuBuildStep> configure;
    QList<SuBuildStep> build;
    QList<SuBuildStep> install;
    QList<SuBuildStep> clean;
};

struct SuBuildConfiguration
{
    QString id;
    QString displayName;
    QString buildSystemId;
    QString buildDirectory;
    QString buildType;
    QString toolchainId;
    QStringList targets;
    QStringList buildArguments;
    QMap<QString, QString> environment;
    int parallelJobs { 0 };
    /// Adapter-specific settings (CMake generator, Cargo features, ...).
    QVariantMap options;
    /// Ordered steps per action. An absent project key resolves to one enabled System step in
    /// every list, which is the pre-step behaviour: configure, then build/install/clean.
    SuBuildSteps steps;
};

struct SuBuildRequest
{
    QString buildId;
    QString projectName;
    QString projectDirectory;
    SuBuildConfiguration configuration;
    /// Resolved executable paths keyed by tool id (`cmake`, `cargo`, `cc`, ...).
    QMap<QString, QString> tools;
    /// Resolved toolchain-provider options (compiler paths, sysroot, target, ...).
    QVariantMap toolchainOptions;
    SuBuildAction action { SuBuildAction::Build };
};

struct SuBuildCommand
{
    QString program;
    QStringList arguments;
    QString workingDirectory;
    QMap<QString, QString> environment;
};

struct SuBuildTarget
{
    QString name;
    QString description;
    QString kind;
};

enum class SuBuildArtifactKind
{
    Executable,
    SharedLibrary,
    StaticLibrary,
    Bundle,
    /// A script run through runnerProgram (Python and other interpreted languages).
    Script,
    Other
};

/**
 * @brief One file produced by a build, as reported by an adapter or found on disk.
 *
 * @details The build service keeps a per-project snapshot of these records so the Executables
 * view and the Run commands do not have to re-resolve the project's build directories. A
 * record is not a run configuration: it identifies a file, its configuration and whether the
 * build system registered that file as a test.
 */
struct SuBuildArtifact
{
    QString projectName;
    QString targetName;
    QString path;
    QString configurationId;
    QString configurationLabel;
    QString buildType;
    QString buildDirectory;
    SuBuildArtifactKind kind { SuBuildArtifactKind::Other };
    bool isTest { false };
    QStringList testNames;
    qint64 size { 0 };
    QDateTime modifiedAt;
    QString discovery;
    /// Interpreted targets: the program that starts path (the interpreter) and arguments
    /// inserted before the script path (for example `python -m`). Empty for native artifacts.
    QString runnerProgram;
    QStringList runnerArguments;
    /// Interpreted targets: the DAP adapter that debugs path, when the language can name it
    /// (Python: `<interpreter> -m debugpy.adapter`). Empty uses the normal debugger store.
    QString debugAdapterProgram;
    QStringList debugAdapterArguments;

    /// A stable label for a normalized configuration id.
    static QString configurationLabelFor(const QString& id, const QString& buildType = {})
    {
        const QString key = id.trimmed().toLower();
        if (key == QLatin1String("debug"))
        {
            return QStringLiteral("Debug");
        }
        if (key == QLatin1String("release"))
        {
            return QStringLiteral("Release");
        }
        if (key == QLatin1String("relwithdebinfo"))
        {
            return QStringLiteral("RelWithDebInfo");
        }
        if (key == QLatin1String("minsizerel"))
        {
            return QStringLiteral("MinSizeRel");
        }
        if (key.isEmpty())
        {
            return {};
        }

        QString label = key;
        label[0] = label[0].toUpper();
        const QString trimmedBuildType = buildType.trimmed();
        if (trimmedBuildType.isEmpty() ||
            label.compare(trimmedBuildType, Qt::CaseInsensitive) == 0)
        {
            return label;
        }
        // A custom configuration such as `asan` or `ci` usually uses the build engine's default
        // Debug type. Returning only the type would make every custom configuration show the same
        // "Debug" label in the toolbar and Build Settings selectors, so keep the id visible.
        return QStringLiteral("%1 (%2)").arg(label, trimmedBuildType);
    }
};

struct SuBuildOutput
{
    QString buildId;
    QString projectName;
    SuBuildPhase phase { SuBuildPhase::Preparing };
    SuBuildStream stream { SuBuildStream::System };
    QString text;
    qint64 sequence { 0 };
    QDateTime timestamp;
};

struct SuBuildDiagnostic
{
    QString buildId;
    QString projectName;
    QString path;
    int line { 0 };
    int column { 0 };
    int endLine { 0 };
    int endColumn { 0 };
    SuBuildSeverity severity { SuBuildSeverity::Error };
    QString code;
    QString message;
    QString source;
    QString category;
};

struct SuBuildProgress
{
    QString buildId;
    QString projectName;
    SuBuildPhase phase { SuBuildPhase::Building };
    int completed { 0 };
    int total { 0 };
    QString label;
};

struct SuBuildResult
{
    QString buildId;
    QString projectName;
    bool success { false };
    bool canceled { false };
    int exitCode { 0 };
    QString message;
    qint64 durationMs { 0 };
};

Q_DECLARE_METATYPE(SuBuildAction)
Q_DECLARE_METATYPE(SuBuildState)
Q_DECLARE_METATYPE(SuBuildPhase)
Q_DECLARE_METATYPE(SuBuildStream)
Q_DECLARE_METATYPE(SuBuildSeverity)
Q_DECLARE_METATYPE(SuBuildConfiguration)
Q_DECLARE_METATYPE(SuBuildRequest)
Q_DECLARE_METATYPE(SuBuildOutput)
Q_DECLARE_METATYPE(SuBuildDiagnostic)
Q_DECLARE_METATYPE(SuBuildProgress)
Q_DECLARE_METATYPE(SuBuildResult)
Q_DECLARE_METATYPE(SuBuildArtifact)
Q_DECLARE_METATYPE(SuBuildArtifactKind)

QT_END_NAMESPACE
