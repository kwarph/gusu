// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuClangdService.h"

#include "SuBuildService.h"
#include "SuClangdRootDiscovery.h"
#include "SuLspConversions.h"
#include "SuProject.h"
#include "SuProjectManager.h"
#include "SuServices.h"

#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonObject>

QT_BEGIN_NAMESPACE

namespace
{
QString normalizedPath(const QString& path)
{
    if (path.isEmpty())
    {
        return {};
    }

    return QDir::cleanPath(QFileInfo { path }.absoluteFilePath());
}

QString clangdLanguageIdForPath(const QString& path)
{
    return QFileInfo { path }.suffix().compare(QStringLiteral("c"), Qt::CaseInsensitive) == 0 ? QStringLiteral("c") :
                                                                                                QStringLiteral("cpp");
}

/// The header/source companion of @p path, or empty when there is none. This mirrors
/// SuCppFilePair (the editor plugin cannot be linked here): the language service opens the
/// companion for one query so a header rename also edits the source that uses the member,
/// regardless of whether clangd's background index has reached that source yet.
QString companionDocumentPath(const QString& path)
{
    const QFileInfo info { path };
    const QString suffix = info.suffix().toLower();
    QStringList candidates;
    if (suffix == QLatin1String { "h" } || suffix == QLatin1String { "hh" } || suffix == QLatin1String { "hpp" } ||
        suffix == QLatin1String { "hxx" })
    {
        candidates = { QStringLiteral("cpp"), QStringLiteral("cc"), QStringLiteral("cxx"), QStringLiteral("c") };
    }
    else if (suffix == QLatin1String { "c" } || suffix == QLatin1String { "cc" } || suffix == QLatin1String { "cpp" } ||
             suffix == QLatin1String { "cxx" })
    {
        candidates = { QStringLiteral("h"), QStringLiteral("hpp"), QStringLiteral("hh"), QStringLiteral("hxx") };
    }
    else
    {
        return {};
    }

    QDir directory = info.absoluteDir();
    for (int depth = 0; depth < 3; ++depth)
    {
        for (const QString& candidateSuffix : std::as_const(candidates))
        {
            const QFileInfo candidate { directory.filePath(info.completeBaseName() + QLatin1Char { '.' } +
                                                           candidateSuffix) };
            if (candidate.isFile())
            {
                return normalizedPath(candidate.absoluteFilePath());
            }
        }

        for (const QString& folder : { QStringLiteral("include"), QStringLiteral("src") })
        {
            for (const QString& candidateSuffix : std::as_const(candidates))
            {
                const QFileInfo candidate { directory.filePath(folder + QLatin1Char { '/' } + info.completeBaseName() +
                                                               QLatin1Char { '.' } + candidateSuffix) };
                if (candidate.isFile())
                {
                    return normalizedPath(candidate.absoluteFilePath());
                }
            }
        }

        if (!directory.cdUp())
        {
            break;
        }
    }

    return {};
}
} // namespace

SuClangdService::SuClangdService(QObject* parent) :
    SuLspSessionService { parent }
{
}

QString SuClangdService::serverId() const
{
    return QStringLiteral("clangd");
}

QString SuClangdService::serverExecutable() const
{
    return mSettings.resolvedExecutable();
}

bool SuClangdService::prepare(QString* error)
{
    Q_UNUSED(error)

    mSettings = SuClangdSettings::load();
    setStatus(serverExecutable().isEmpty() ? tr("clangd: executable not found") : QString {});
    return true;
}

QStringList SuClangdService::serverArguments(const SuLspRoot& root) const
{
    QStringList arguments {
        mSettings.backgroundIndex ? QStringLiteral("--background-index=1") : QStringLiteral("--background-index=0"),
        QStringLiteral("--clang-tidy=0"),
        QStringLiteral("--log=error"),
        QStringLiteral("--header-insertion=never"),
    };

    if (!root.auxiliary.isEmpty())
    {
        arguments.append(QStringLiteral("--compile-commands-dir=%1").arg(root.auxiliary));
    }

    // A project .clang-format still wins; clangd uses this preset only when none is found.
    // Extra arguments follow so an explicit --fallback-style there can override this choice.
    arguments.append(QStringLiteral("--fallback-style=%1").arg(mSettings.fallbackStyle));
    arguments.append(mSettings.extraArguments);
    return arguments;
}

bool SuClangdService::discoverRoot(const QString& path,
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

    QList<SuClangdProjectRoot> clangdProjects;
    clangdProjects.reserve(projects.size());
    for (const SuLspProject& project : projects)
    {
        clangdProjects.append({ project.name, project.location });
    }

    SuClangdRoot discovered = SuClangdRootDiscovery::discover(normalizedPath(path), clangdProjects);

    // CMake writes compile_commands.json into the configured build directory (for example
    // build/debug), not necessarily <project>/build. The build service is the source of truth;
    // pass that directory to clangd as --compile-commands-dir.
    if (auto* buildService = SuServices::get<SuBuildService>(); buildService && !discovered.projectName.isEmpty())
    {
        QString error;
        const SuBuildRequest request =
            buildService->requestForProject(discovered.projectName, SuBuildAction::Build, &error);
        if (error.isEmpty())
        {
            SuClangdRootDiscovery::useBuildDirectory(discovered, request.configuration.buildDirectory);
        }
    }

    root->root = discovered.root;
    root->auxiliary = discovered.compileCommandsDir;
    root->projectName = discovered.projectName;
    return true;
}

QString SuClangdService::languageIdForPath(const QString& path) const
{
    return clangdLanguageIdForPath(path);
}

QString SuClangdService::queryCompanion(const QString& path) const
{
    return companionDocumentPath(path);
}

bool SuClangdService::refreshesClosedFilesOnDisk() const
{
    // clangd 23's ClangdServer::onFileEvent is still a FIXME, so workspace/didChangeWatchedFiles
    // does not invalidate a closed file's shard. Parsing the changed file again does.
    return true;
}

QList<SuCodeAction> SuClangdService::convertCodeActions(const QJsonValue& value) const
{
    return SuLspConversions::codeActionsFromJson(value, [](const QString& command, const QJsonArray& arguments)
    {
        if (command == QStringLiteral("clangd.applyFix") && !arguments.isEmpty())
        {
            return SuLspConversions::workspaceEditFromJson(arguments.at(0));
        }
        if (command == QStringLiteral("clangd.applyTweak") && arguments.size() >= 2)
        {
            return SuLspConversions::workspaceEditFromJson(arguments.at(1));
        }
        return SuWorkspaceEdit {};
    });
}

QT_END_NAMESPACE
