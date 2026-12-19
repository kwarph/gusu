// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuBuildServiceProvider.h"
#include "SuBuildProblems.h"
#include "SuBuildServiceImpl.h"
#include "SuProblems.h"
#include "SuProblemManager.h"
#include "SuProjectManager.h"
#include "SuServices.h"
#include "PluginInfo.h"

QT_BEGIN_NAMESPACE

// -----------------------------------------------------------------------------

QString SuBuildServiceProvider::category() const
{
    return SuService::Category;
}

void SuBuildServiceProvider::doRegisterContributions()
{
    auto buildService = std::make_unique<SuBuildServiceImpl>();
    SuBuildServiceImpl* service = buildService.get();

    connect(buildService.get(), &SuBuildService::stateChanged,
            [](const QString& projectName, const QString&, SuBuildState state)
    {
        if (state == SuBuildState::Preparing)
        {
            problemManager->removeBuildProblems(projectName);
        }
    });

    connect(buildService.get(), &SuBuildService::diagnostic, [](const SuBuildDiagnostic& diagnostic)
    {
        const SuProblem problem = SuBuildProblems::fromDiagnostic(diagnostic);
        problemManager->addProblems(problem.ownerId, { problem });
    });

    connect(projectManager, &SuProjectManager::projectRemoved, [](const QString& projectName)
    {
        problemManager->clearProject(projectName);
    });

    // A new or reopened project has a build directory worth scanning. Removal clears the
    // snapshot; rename clears the old key and scans the new one.
    connect(projectManager, &SuProjectManager::projectAdded, service,
            [service](const QString& projectName) { service->refreshArtifacts(projectName); });
    connect(projectManager, &SuProjectManager::projectOpened, service,
            [service](const QString& projectName) { service->refreshArtifacts(projectName); });
    connect(projectManager, &SuProjectManager::projectRemoved, service,
            [service](const QString& projectName) { service->refreshArtifacts(projectName); });
    connect(projectManager, &SuProjectManager::projectRenamed, service,
            [service](const QString& newName, const QString& oldName)
    {
        service->refreshArtifacts(oldName);
        service->refreshArtifacts(newName);
    });
    connect(projectManager, &SuProjectManager::projectRelocated, service,
            [service](const QString&, const QString&)
    {
        service->refreshArtifacts();
    });

    SuServices::add<SuBuildService>(std::move(buildService));
}

QCW_PLUGIN_IMPLEMENT(SuBuildServiceProvider, "gusu.SuBuildService")

QT_END_NAMESPACE
