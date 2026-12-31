// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuPythonAnalyzerService.h"

#include "SuBuildService.h"
#include "SuInterpreterStore.h"
#include "SuPythonInterpreterScanner.h"
#include "SuPythonRootDiscovery.h"
#include "SuServices.h"

#include <QDir>
#include <QFileInfo>

QT_BEGIN_NAMESPACE

namespace
{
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
    if (directory == QStringLiteral("/"))
    {
        return path.startsWith(QLatin1Char { '/' });
    }
    return path.startsWith(directory + QLatin1Char { '/' });
}

SuPythonToolLocation locateTypeChecker(const SuInterpreterEntry& interpreter, const QString& projectDirectory)
{
    const SuPythonToolSpec selected = SuPythonTool::selectedTypeChecker();
    if (const SuPythonToolLocation location = SuPythonTool::locate(selected, interpreter, projectDirectory);
        location.isValid())
    {
        return location;
    }
    // A project may have a different type checker installed than the workspace default. Fall
    // back through the standard tool order instead of disabling the language service.
    for (const SuPythonToolSpec& spec : SuPythonTool::typeCheckers())
    {
        if (spec.id == selected.id)
        {
            continue;
        }
        if (const SuPythonToolLocation location = SuPythonTool::locate(spec, interpreter, projectDirectory);
            location.isValid())
        {
            return location;
        }
    }
    return {};
}
} // namespace

SuPythonAnalyzerService::SuPythonAnalyzerService(QObject* parent) :
    SuLspSessionService { parent }
{
}

QString SuPythonAnalyzerService::serverId() const
{
    return QStringLiteral("python");
}

QString SuPythonAnalyzerService::serverExecutable() const
{
    return locateTypeChecker(SuPythonInterpreterScanner::defaultInterpreter(), {}).program;
}

QString SuPythonAnalyzerService::serverExecutableForRoot(const SuLspRoot& root) const
{
    return toolForRoot(root).program;
}

QStringList SuPythonAnalyzerService::serverArguments(const SuLspRoot& root) const
{
    const SuPythonToolLocation location = toolForRoot(root);
    if (!location.isValid())
    {
        return {};
    }
    return location.arguments + SuPythonToolSettings::extraArguments();
}

bool SuPythonAnalyzerService::isAvailable() const
{
    if (!serverExecutable().isEmpty())
    {
        return true;
    }
    const SuPythonToolSpec selected = SuPythonTool::selectedTypeChecker();
    for (const SuInterpreterEntry& entry : SuInterpreterStore::entries(QStringLiteral("python")))
    {
        if (locateTypeChecker(entry, {}).isValid())
        {
            return true;
        }
    }
    return SuPythonTool::locate(selected, {}, {}).isValid();
}

bool SuPythonAnalyzerService::discoverRoot(const QString& path,
                                           const QString& contextPath,
                                           const QList<SuLspProject>& projects,
                                           SuLspRoot* root) const
{
    Q_UNUSED(contextPath)
    if (!root)
    {
        return false;
    }
    *root = SuPythonRootDiscovery::discover(path, projects);
    return !root->root.isEmpty();
}

QString SuPythonAnalyzerService::languageIdForPath(const QString& path) const
{
    Q_UNUSED(path)
    return QStringLiteral("python");
}

SuInterpreterEntry SuPythonAnalyzerService::interpreterForRoot(const SuLspRoot& root) const
{
    if (!root.projectName.isEmpty())
    {
        auto* buildService = SuServices::get<SuBuildService>();
        if (buildService)
        {
            QString error;
            const SuBuildRequest request =
                buildService->requestForProject(root.projectName, SuBuildAction::Build, &error);
            if (error.isEmpty())
            {
                const QString executable = request.toolchainOptions.value(QStringLiteral("interpreter")).toString();
                if (!executable.isEmpty())
                {
                    const SuInterpreterEntry probed = SuPythonInterpreterScanner::probe(
                        executable, request.toolchainOptions.value(QStringLiteral("interpreterKind")).toString());
                    if (probed.isValid())
                    {
                        return probed;
                    }
                    SuInterpreterEntry entry;
                    entry.id = QStringLiteral("project");
                    entry.executable = executable;
                    entry.environmentPath =
                        request.toolchainOptions.value(QStringLiteral("environmentPath")).toString();
                    entry.kind = request.toolchainOptions.value(QStringLiteral("interpreterKind")).toString();
                    return entry;
                }
            }
        }
    }
    return SuPythonInterpreterScanner::defaultInterpreter(root.root);
}

SuPythonToolLocation SuPythonAnalyzerService::toolForRoot(const SuLspRoot& root) const
{
    return locateTypeChecker(interpreterForRoot(root), root.root);
}

void SuPythonAnalyzerService::extendInitializeParams(QJsonObject& params, const SuLspRoot& root) const
{
    Q_UNUSED(root)
    QJsonObject capabilities = params.value(QStringLiteral("capabilities")).toObject();
    QJsonObject workspace = capabilities.value(QStringLiteral("workspace")).toObject();
    workspace.insert(QStringLiteral("workspaceFolders"), true);
    QJsonObject workspaceEdit = workspace.value(QStringLiteral("workspaceEdit")).toObject();
    workspaceEdit.insert(QStringLiteral("documentChanges"), true);
    workspace.insert(QStringLiteral("workspaceEdit"), workspaceEdit);
    capabilities.insert(QStringLiteral("workspace"), workspace);
    params.insert(QStringLiteral("capabilities"), capabilities);
}

QJsonValue SuPythonAnalyzerService::configurationForSection(const QString& section, const SuLspRoot& root) const
{
    if (section != QLatin1String("python") && section != QLatin1String("python.analysis") &&
        section != QLatin1String("pyright") && section != QLatin1String("basedpyright"))
    {
        return QJsonObject {};
    }
    const SuInterpreterEntry interpreter = interpreterForRoot(root);
    if (!interpreter.isValid())
    {
        return QJsonObject {};
    }
    QJsonObject result;
    result.insert(QStringLiteral("pythonPath"), interpreter.executable);
    return result;
}

bool SuPythonAnalyzerService::acceptsDiagnosticsForClosedPath(const QString& path, const SuLspRoot& root) const
{
    if (!path.endsWith(QLatin1String { ".py" }) && !path.endsWith(QLatin1String { ".pyi" }))
    {
        return false;
    }
    return isUnder(QDir::cleanPath(QFileInfo { path }.absoluteFilePath()), root.root);
}

bool SuPythonAnalyzerService::handleServerRequestExtra(const QString& method,
                                                       const QJsonObject& params,
                                                       QJsonValue* result)
{
    Q_UNUSED(params)
    if (method == QLatin1String("workspace/applyEdit"))
    {
        if (result)
        {
            *result = QJsonObject { { QStringLiteral("applied"), false } };
        }
        return true;
    }
    if (method == QLatin1String("window/showMessageRequest"))
    {
        if (result)
        {
            *result = QJsonValue::Null;
        }
        return true;
    }
    return false;
}

QT_END_NAMESPACE
