// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuPythonBuildSystem.h"

#include "PluginInfo.h"

#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QSet>

#include <algorithm>

QT_BEGIN_NAMESPACE

namespace
{
bool isExcludedDirectory(const QString& name)
{
    static const QSet<QString> excluded {
        QStringLiteral(".git"),        QStringLiteral(".venv"),         QStringLiteral("venv"),
        QStringLiteral("env"),         QStringLiteral(".tox"),          QStringLiteral(".nox"),
        QStringLiteral("__pycache__"), QStringLiteral("node_modules"),  QStringLiteral(".mypy_cache"),
        QStringLiteral(".ruff_cache"), QStringLiteral("site-packages"),
    };
    return name.startsWith(QLatin1Char('.')) || excluded.contains(name);
}

bool isUnder(const QString& path, const QString& directory)
{
    if (path.isEmpty() || directory.isEmpty())
    {
        return false;
    }
    if (path == directory)
    {
        return true;
    }
    return path.startsWith(directory + QLatin1Char('/'));
}
} // namespace

QCW_PLUGIN_IMPLEMENT(SuPythonBuildSystem, "gusu.SuPythonBuildSystem")

QString SuPythonBuildSystem::buildSystemId() const
{
    return QStringLiteral("python");
}

SuBuildSystemDescriptor SuPythonBuildSystem::descriptor() const
{
    SuBuildSystemDescriptor descriptor;
    descriptor.id = QStringLiteral("python");
    descriptor.displayName = tr("Python");
    descriptor.defaultToolchainId = QStringLiteral("python");
    descriptor.hasConfigureStep = false;
    descriptor.hasBuildStep = false;

    SuBuildToolSpec python;
    python.id = QStringLiteral("python");
    python.label = tr("Python interpreter:");
    python.description = tr("The Python interpreter used when the project has no selected interpreter.");
    python.executableNames = { QStringLiteral("python3"), QStringLiteral("python") };
    python.environmentVariable = QStringLiteral("PYTHON");
    python.versionArgument = QStringLiteral("--version");
    python.required = false;

    SuBuildSettingField defaultInterpreter;
    defaultInterpreter.key = QStringLiteral("defaultToolchain");
    defaultInterpreter.label = tr("Python interpreter:");
    defaultInterpreter.toolTip = tr("Selected in the Python status bar. Empty uses automatic detection.");
    defaultInterpreter.kind = SuBuildSettingKind::InterpreterChoice;
    defaultInterpreter.toolchainProviderId = QStringLiteral("python");

    descriptor.tools = { python };
    descriptor.options = { defaultInterpreter };
    return descriptor;
}

void SuPythonBuildSystem::doRegisterContributions()
{
    // Python has no configure/build/install steps and no Debug/Release configuration UI. The
    // adapter stays internal for interpreted run targets; the interpreter is chosen in the
    // profile's status bar and configured from Python > Interpreter.
}

QList<SuBuildCommand> SuPythonBuildSystem::configureCommands(const SuBuildRequest&) const
{
    return {};
}

QList<SuBuildCommand> SuPythonBuildSystem::buildCommands(const SuBuildRequest&) const
{
    return {};
}

QList<SuBuildCommand> SuPythonBuildSystem::cleanCommands(const SuBuildRequest&) const
{
    return {};
}

QList<SuBuildCommand> SuPythonBuildSystem::installCommands(const SuBuildRequest&) const
{
    return {};
}

bool SuPythonBuildSystem::validate(const SuBuildRequest& request, QString* error) const
{
    if (request.tools.value(QStringLiteral("python")).isEmpty())
    {
        if (error)
        {
            *error = tr("No Python interpreter is selected or found on PATH.");
        }
        return false;
    }
    if (error)
    {
        error->clear();
    }
    return true;
}

QString SuPythonBuildSystem::defaultBuildDirectory(const QString& projectDirectory, const QString&) const
{
    // Python has no build tree; keeping the "build directory" at the project root avoids
    // creating an empty build/<configuration> directory.
    return projectDirectory;
}

QList<SuBuildArtifact> SuPythonBuildSystem::artifacts(const SuBuildRequest& request) const
{
    const QString interpreter = request.tools.value(QStringLiteral("python"));
    if (interpreter.isEmpty() || !QFileInfo { interpreter }.isFile() || !QFileInfo { interpreter }.isExecutable())
    {
        return {};
    }

    const QDir project { request.projectDirectory };
    const QString projectRoot = QDir::cleanPath(project.absolutePath());
    const QString buildRoot = QDir::cleanPath(request.configuration.buildDirectory);
    const bool hasSeparateBuildRoot = buildRoot != projectRoot;
    QList<SuBuildArtifact> artifacts;
    QDirIterator iterator(project.absolutePath(), { QStringLiteral("*.py") }, QDir::Files,
                          QDirIterator::Subdirectories | QDirIterator::NoIteratorFlags);
    while (iterator.hasNext())
    {
        const QString path = QDir::cleanPath(iterator.next());
        const QString relative = project.relativeFilePath(path);
        const QStringList parts = relative.split(QLatin1Char('/'), Qt::SkipEmptyParts);
        bool excluded = parts.isEmpty();
        for (int index = 0; index + 1 < parts.size(); ++index)
        {
            if (isExcludedDirectory(parts.at(index)))
            {
                excluded = true;
                break;
            }
        }
        if (excluded || (hasSeparateBuildRoot && isUnder(path, buildRoot)))
        {
            continue;
        }

        SuBuildArtifact artifact;
        artifact.projectName = request.projectName;
        artifact.targetName = relative;
        artifact.path = path;
        artifact.configurationId = request.configuration.id;
        artifact.configurationLabel = request.configuration.displayName;
        artifact.buildType = request.configuration.buildType;
        artifact.buildDirectory = request.configuration.buildDirectory;
        artifact.kind = SuBuildArtifactKind::Script;
        artifact.size = QFileInfo { path }.size();
        artifact.modifiedAt = QFileInfo { path }.lastModified().toUTC();
        artifact.discovery = QStringLiteral("python");
        artifact.runnerProgram = interpreter;
        artifact.debugAdapterProgram = interpreter;
        artifact.debugAdapterArguments = { QStringLiteral("-m"), QStringLiteral("debugpy.adapter") };
        artifacts.append(artifact);
    }
    std::sort(artifacts.begin(), artifacts.end(), [](const SuBuildArtifact& left, const SuBuildArtifact& right)
    {
        return QString::compare(left.targetName, right.targetName, Qt::CaseInsensitive) < 0;
    });
    return artifacts;
}

QT_END_NAMESPACE
