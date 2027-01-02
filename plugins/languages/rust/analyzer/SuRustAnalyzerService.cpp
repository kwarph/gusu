// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuRustAnalyzerService.h"

#include "SuBuildService.h"
#include "SuProject.h"
#include "SuRustAnalyzerRootDiscovery.h"
#include "SuServices.h"

#include <QDir>
#include <QFileInfo>
#include <QJsonArray>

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
} // namespace

SuRustAnalyzerService::SuRustAnalyzerService(QObject* parent) :
    SuLspSessionService { parent }
{
}

QString SuRustAnalyzerService::serverId() const
{
    return QStringLiteral("rust-analyzer");
}

QString SuRustAnalyzerService::serverExecutable() const
{
    return mSettings.resolvedExecutable();
}

bool SuRustAnalyzerService::prepare(QString* error)
{
    Q_UNUSED(error)

    mSettings = SuRustAnalyzerSettings::load();
    setStatus(serverExecutable().isEmpty() ? tr("rust-analyzer: executable not found") : QString {});
    return true;
}

QStringList SuRustAnalyzerService::serverArguments(const SuLspRoot& root) const
{
    Q_UNUSED(root)
    return mSettings.extraArguments;
}

QProcessEnvironment SuRustAnalyzerService::serverEnvironment(const SuLspRoot& root) const
{
    // rust-analyzer must analyze with the same toolchain the project builds with. An already
    // resolved Cargo request carries the selected rustup toolchain and rustc; without them it
    // falls back to rustup's default, which is what the user gets from a terminal anyway.
    if (root.projectName.isEmpty())
    {
        return {};
    }

    auto* buildService = SuServices::get<SuBuildService>();
    if (!buildService)
    {
        return {};
    }

    QString error;
    const SuBuildRequest request = buildService->requestForProject(root.projectName, SuBuildAction::Build, &error);
    if (!error.isEmpty())
    {
        return {};
    }

    const QString toolchain = request.toolchainOptions.value(QStringLiteral("toolchain")).toString();
    const QString rustc = request.tools.value(QStringLiteral("rustc"));
    if (toolchain.isEmpty() && rustc.isEmpty())
    {
        return {};
    }

    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    if (!toolchain.isEmpty())
    {
        environment.insert(QStringLiteral("RUSTUP_TOOLCHAIN"), toolchain);
    }
    if (!rustc.isEmpty())
    {
        environment.insert(QStringLiteral("RUSTC"), rustc);
    }
    return environment;
}

bool SuRustAnalyzerService::discoverRoot(const QString& path,
                                         const QString& contextPath,
                                         const QList<SuLspProject>& projects,
                                         SuLspRoot* root) const
{
    // The base already reused the context session when there is one; discovery is independent
    // of the navigation source.
    Q_UNUSED(contextPath)

    if (!root)
    {
        return false;
    }

    *root = SuRustAnalyzerRootDiscovery::discover(path, projects);
    return !root->root.isEmpty();
}

QString SuRustAnalyzerService::languageIdForPath(const QString& path) const
{
    Q_UNUSED(path)
    return QStringLiteral("rust");
}

void SuRustAnalyzerService::extendInitializeParams(QJsonObject& params, const SuLspRoot& root) const
{
    Q_UNUSED(root)

    QJsonObject capabilities = params.value(QStringLiteral("capabilities")).toObject();

    // Rust documents are identified by workspace folders; documentChanges lets rename and
    // code actions carry edits per document instead of a flat path map.
    QJsonObject workspace = capabilities.value(QStringLiteral("workspace")).toObject();
    workspace.insert(QStringLiteral("workspaceFolders"), true);
    QJsonObject workspaceEdit = workspace.value(QStringLiteral("workspaceEdit")).toObject();
    workspaceEdit.insert(QStringLiteral("documentChanges"), true);
    workspace.insert(QStringLiteral("workspaceEdit"), workspaceEdit);
    capabilities.insert(QStringLiteral("workspace"), workspace);

    // rust-analyzer only offers the auto-import completion (and its `use` edit) when the client
    // advertises resolve support; the edit itself arrives on completionItem/resolve.
    QJsonObject textDocument = capabilities.value(QStringLiteral("textDocument")).toObject();
    QJsonObject completion = textDocument.value(QStringLiteral("completion")).toObject();
    QJsonObject completionItem = completion.value(QStringLiteral("completionItem")).toObject();
    completionItem.insert(QStringLiteral("resolveSupport"),
                          QJsonObject { { QStringLiteral("properties"),
                                          QJsonArray { QStringLiteral("documentation"), QStringLiteral("detail"),
                                                       QStringLiteral("additionalTextEdits") } } });
    completion.insert(QStringLiteral("completionItem"), completionItem);
    textDocument.insert(QStringLiteral("completion"), completion);
    capabilities.insert(QStringLiteral("textDocument"), textDocument);

    params.insert(QStringLiteral("capabilities"), capabilities);

    QJsonObject initialization;
    initialization.insert(QStringLiteral("diagnostics"), QJsonObject { { QStringLiteral("enable"), true } });
    // gusu only consumes pushed diagnostics. With cache priming enabled, rust-analyzer finishes
    // a workspace load by publishing an empty list for an open file and does not publish the
    // real analysis until the file text changes (rust-lang/rust-analyzer#23725). Correctness of
    // the first publication matters more than warming the analysis caches.
    initialization.insert(QStringLiteral("cachePriming"), QJsonObject { { QStringLiteral("enable"), false } });
    // rust-analyzer watches Cargo.toml and sources itself, so the client does not have to relay
    // workspace/didChangeWatchedFiles.
    initialization.insert(QStringLiteral("files"), QJsonObject { { QStringLiteral("watcher"), QStringLiteral("server") } });
    initialization.insert(QStringLiteral("inlayHints"),
                          QJsonObject { { QStringLiteral("bindingModeHints"),
                                          QJsonObject { { QStringLiteral("enable"), false } } } });
    if (mSettings.checkOnSave)
    {
        initialization.insert(QStringLiteral("check"),
                              QJsonObject { { QStringLiteral("command"), mSettings.checkCommand },
                                            { QStringLiteral("workspace"), false } });
    }
    else
    {
        initialization.insert(QStringLiteral("checkOnSave"), false);
    }
    params.insert(QStringLiteral("initializationOptions"), initialization);
}

bool SuRustAnalyzerService::acceptsDiagnosticsForClosedPath(const QString& path, const SuLspRoot& root) const
{
    // A workspace check reports errors in files the user has not opened. Keeping those records
    // is what makes Problems useful after editing a dependency; the session stop clears them.
    if (!path.endsWith(QLatin1String { ".rs" }))
    {
        return false;
    }

    return isUnder(QDir::cleanPath(QFileInfo { path }.absoluteFilePath()), root.root);
}

bool SuRustAnalyzerService::handleServerRequestExtra(const QString& method,
                                                     const QJsonObject& params,
                                                     QJsonValue* result)
{
    Q_UNUSED(params)

    if (method == QLatin1String("workspace/applyEdit"))
    {
        // rust-analyzer returns inline edits for the actions gusu offers; the rare command that
        // asks the client to apply an edit is declined instead of leaving the request hanging.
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

bool SuRustAnalyzerService::handleNotificationExtra(const QString& method,
                                                    const QJsonObject& params,
                                                    QString* status)
{
    if (method == QLatin1String("experimental/serverStatus"))
    {
        const QString health = params.value(QStringLiteral("health")).toString();
        if (!health.isEmpty() && health != QLatin1String("ok") && status)
        {
            *status = tr("rust-analyzer: %1").arg(health);
        }
        return true;
    }

    return false;
}

QT_END_NAMESPACE
