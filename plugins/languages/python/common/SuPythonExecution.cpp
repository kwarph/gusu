// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuPythonExecution.h"

#include "SuInterpreterStore.h"
#include "SuDebugService.h"
#include "SuProject.h"
#include "SuProjectManager.h"
#include "SuPythonInterpreterScanner.h"
#include "SuRunService.h"
#include "SuServices.h"
#include "SuTextEditor.h"

#include <QDir>
#include <QFileInfo>

QT_BEGIN_NAMESPACE

namespace
{
QString resolvedScriptPath(const SuProject* project, const SuPythonRunConfiguration& configuration)
{
    QString path = configuration.scriptPath.trimmed();
    if (path.isEmpty() || QDir::isAbsolutePath(path) || !project)
    {
        return QDir::cleanPath(path);
    }
    return QDir::cleanPath(QDir { project->location() }.filePath(path));
}

QString projectDirectory(const SuProject* project, const QString& scriptPath, const QString& workingDirectory)
{
    if (project)
    {
        return QDir::cleanPath(project->location());
    }
    if (!workingDirectory.trimmed().isEmpty())
    {
        return QDir::cleanPath(workingDirectory);
    }
    return scriptPath.isEmpty() ? QString {} : QFileInfo { scriptPath }.absolutePath();
}

QString resolvedWorkingDirectory(const SuProject* project, const QString& workingDirectory)
{
    const QString trimmed = workingDirectory.trimmed();
    if (trimmed.isEmpty())
    {
        return {};
    }
    if (QDir::isAbsolutePath(trimmed) || !project)
    {
        return QDir::cleanPath(trimmed);
    }
    return QDir::cleanPath(QDir { project->location() }.filePath(trimmed));
}

void setError(QString* error, const QString& message)
{
    if (error)
    {
        *error = message;
    }
}
} // namespace

SuInterpreterEntry SuPythonExecution::resolveInterpreter(const SuProject* project,
                                                         const QString& interpreterId,
                                                         const QString& projectDirectory)
{
    if (!interpreterId.trimmed().isEmpty())
    {
        const SuInterpreterEntry entry = SuInterpreterStore::entry(QStringLiteral("python"), interpreterId);
        if (entry.isValid())
        {
            return entry;
        }
    }

    if (project)
    {
        const QString selected = project->settingValue(QStringLiteral("build/python/defaultToolchain")).toString();
        if (!selected.trimmed().isEmpty())
        {
            const SuInterpreterEntry entry = SuInterpreterStore::entry(QStringLiteral("python"), selected);
            if (entry.isValid())
            {
                return entry;
            }
        }
    }

    return SuPythonInterpreterScanner::defaultInterpreter(projectDirectory);
}

SuRunRequest
SuPythonExecution::runRequest(SuProject* project, const SuPythonRunConfiguration& configuration, QString* error)
{
    SuPythonRunConfiguration effective = configuration;
    if (effective.isScript())
    {
        effective.scriptPath = resolvedScriptPath(project, effective);
    }

    if (!effective.isValid(error))
    {
        return {};
    }

    const QString scriptPath = effective.isScript() ? effective.scriptPath : QString {};
    const QString root = projectDirectory(project, scriptPath, effective.workingDirectory);
    const SuInterpreterEntry interpreter = resolveInterpreter(project, effective.interpreterId, root);
    if (!interpreter.isValid() || !QFileInfo { interpreter.executable }.isFile() ||
        !QFileInfo { interpreter.executable }.isExecutable())
    {
        setError(error, tr("No Python interpreter is available. Select one in the Python toolbar selector."));
        return {};
    }
    if (!effective.isScript() && root.isEmpty())
    {
        setError(error, tr("A module needs a project or a working directory."));
        return {};
    }

    SuRunRequest request;
    request.projectName = project ? project->name() : QString {};
    request.projectDirectory = root;
    request.targetName = effective.displayName();
    request.executablePath = interpreter.executable;
    request.arguments =
        effective.isScript() ? QStringList { scriptPath } : QStringList { QStringLiteral("-m"), effective.moduleName };
    request.arguments.append(effective.arguments);
    const QString requestedWorkingDirectory = resolvedWorkingDirectory(project, effective.workingDirectory);
    request.workingDirectory = requestedWorkingDirectory.isEmpty() ? root : requestedWorkingDirectory;
    request.environment = effective.environment;
    request.buildDirectory = root;
    if (error)
    {
        error->clear();
    }
    return request;
}

SuDebugLaunchRequest
SuPythonExecution::debugRequest(SuProject* project, const SuPythonRunConfiguration& configuration, QString* error)
{
    SuPythonRunConfiguration effective = configuration;
    if (effective.isScript())
    {
        effective.scriptPath = resolvedScriptPath(project, effective);
    }

    if (!effective.isValid(error))
    {
        return {};
    }

    const QString scriptPath = effective.isScript() ? effective.scriptPath : QString {};
    const QString root = projectDirectory(project, scriptPath, effective.workingDirectory);
    const SuInterpreterEntry interpreter = resolveInterpreter(project, effective.interpreterId, root);
    if (!interpreter.isValid() || !QFileInfo { interpreter.executable }.isFile() ||
        !QFileInfo { interpreter.executable }.isExecutable())
    {
        setError(error, tr("No Python interpreter is available. Select one in the Python toolbar selector."));
        return {};
    }
    if (!effective.isScript() && root.isEmpty())
    {
        setError(error, tr("A module needs a project or a working directory."));
        return {};
    }

    SuDebugLaunchRequest request;
    request.mode = SuDebugLaunchRequest::Mode::Launch;
    if (effective.isScript())
    {
        request.program = scriptPath;
    }
    else
    {
        request.moduleName = effective.moduleName;
    }
    request.arguments = effective.arguments;
    const QString requestedWorkingDirectory = resolvedWorkingDirectory(project, effective.workingDirectory);
    request.workingDirectory = requestedWorkingDirectory.isEmpty() ? root : requestedWorkingDirectory;
    request.environment = effective.environment;
    request.interpreter = interpreter.executable;
    request.adapterProgram = interpreter.executable;
    request.adapterArguments = { QStringLiteral("-m"), QStringLiteral("debugpy.adapter") };
    request.stopOnEntry = false;
    request.stopAtMain = false;
    if (error)
    {
        error->clear();
    }
    return request;
}

QString SuPythonExecution::startRun(QWidget* origin,
                                    SuProject* project,
                                    const SuPythonRunConfiguration& configuration,
                                    QString* error)
{
    const SuRunRequest request = runRequest(project, configuration, error);
    if (request.executablePath.isEmpty())
    {
        return {};
    }

    auto* service = SuServices::get<SuRunService>();
    if (!service)
    {
        setError(error, tr("The run service is not available."));
        return {};
    }
    return service->start(request, origin, error);
}

bool SuPythonExecution::startDebug(QWidget* origin,
                                   SuProject* project,
                                   const SuPythonRunConfiguration& configuration,
                                   QString* error)
{
    const SuDebugLaunchRequest request = debugRequest(project, configuration, error);
    if (request.program.isEmpty() && request.moduleName.isEmpty())
    {
        return false;
    }

    auto* service = SuServices::get<SuDebugService>();
    if (!service)
    {
        setError(error, tr("The debug service is not available."));
        return false;
    }
    if (!service->startSession(origin, request))
    {
        setError(error, tr("The debug session could not be started."));
        return false;
    }
    return true;
}

bool SuPythonExecution::runEditorFile(QWidget* origin, SuTextEditor* editor, bool debug, QString* error)
{
    if (!editor)
    {
        setError(error, tr("Open a Python file first."));
        return false;
    }
    if (editor->isSnapshot())
    {
        setError(error, tr("A historical snapshot cannot be run."));
        return false;
    }

    const QString path = editor->filePath();
    if (path.isEmpty())
    {
        setError(error, tr("Save the file before running."));
        return false;
    }
    if (editor->isModified() && !editor->saveDocument(error))
    {
        return false;
    }

    SuPythonRunConfiguration configuration;
    configuration.name = QFileInfo { path }.fileName();
    configuration.kind = SuPythonRunTargetKind::Script;
    configuration.scriptPath = path;

    SuProjectManager* manager = SuProjectManager::instance();
    SuProject* project = manager ? manager->containingProject(path) : nullptr;
    if (debug)
    {
        return startDebug(origin, project, configuration, error);
    }
    return !startRun(origin, project, configuration, error).isEmpty();
}

QT_END_NAMESPACE
