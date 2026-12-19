// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuExecutablesViewCreator.h"

#include "PluginInfo.h"
#include "SuBuildService.h"
#include "SuExecutablesModel.h"
#include "SuExecutablesProxyModel.h"
#include "SuExecutablesView.h"
#include "SuProject.h"
#include "SuProjectManager.h"
#include "SuRunViewTypes.h"
#include "SuIconNames.h"
#include "SuIcons.h"
#include "SuServices.h"

#include <QcwThemeIcons.h>

#include <QTreeView>
#include <QDebug>

QT_BEGIN_NAMESPACE

QString SuExecutablesViewCreator::defaultWindowTitle() const
{
    return tr("Executables");
}

QIcon SuExecutablesViewCreator::defaultViewIcon() const
{
    return SuIcons::icon(SuIconNames::ViewExecutables);
}

QcwView* SuExecutablesViewCreator::doCreate(QWidget* parent, const QList<QVariant>& args)
{
    Q_UNUSED(args);

    if (!mModel)
    {
        mModel = new SuExecutablesModel { this };
    }
    attachBuildService();

    mModel->setProjects(openProjectNames());
    if (mBuildService)
    {
        for (const QString& projectName : openProjectNames())
        {
            mModel->setArtifacts(projectName, mBuildService->artifactsForProject(projectName));
        }
    }

    auto* view = new SuExecutablesView { parent };
    if (!view->setupUi(mModel, new SuExecutablesProxyModel { view }, false, true, true))
    {
        view->deleteLater();
        return nullptr;
    }

    view->internalView()->sortByColumn(0, Qt::AscendingOrder);

    return view;
}

void SuExecutablesViewCreator::attachBuildService()
{
    if (mBuildService)
    {
        return;
    }

    mBuildService = SuServices::get<SuBuildService>();
    if (!mBuildService)
    {
        return;
    }

    connect(mBuildService, &SuBuildService::artifactsChanged, this,
            [this](const QString& projectName, const QList<SuBuildArtifact>& artifacts)
    {
        if (mModel)
        {
            mModel->setArtifacts(projectName, artifacts);
        }
    });

    connect(mBuildService, &SuBuildService::artifactRefreshFailed, this,
            [](const QString& projectName, const QString& message)
    {
        qWarning().noquote() << "SuExecutablesView: artifact refresh failed for" << projectName << ":" << message;
    });

    const auto syncProjects = [this]()
    {
        if (!mModel)
        {
            return;
        }
        mModel->setProjects(openProjectNames());
        if (mBuildService)
        {
            for (const QString& projectName : openProjectNames())
            {
                mModel->setArtifacts(projectName, mBuildService->artifactsForProject(projectName));
            }
        }
    };

    connect(projectManager, &SuProjectManager::projectAdded, this, [syncProjects](const QString&)
    {
        syncProjects();
    });
    connect(projectManager, &SuProjectManager::projectRemoved, this, [syncProjects](const QString&)
    {
        syncProjects();
    });
    connect(projectManager, &SuProjectManager::projectOpened, this, [syncProjects](const QString&)
    {
        syncProjects();
    });
    connect(projectManager, &SuProjectManager::projectClosed, this, [syncProjects](const QString&)
    {
        syncProjects();
    });
    connect(projectManager, &SuProjectManager::projectRenamed, this, [syncProjects](const QString&, const QString&)
    {
        syncProjects();
    });

    refreshProjects();
}

void SuExecutablesViewCreator::refreshProjects()
{
    if (mBuildService)
    {
        mBuildService->refreshArtifacts();
    }
}

QStringList SuExecutablesViewCreator::openProjectNames() const
{
    QStringList names;
    for (SuProject* project : projectManager->allProjects())
    {
        if (project && project->isOpened())
        {
            names.append(project->name());
        }
    }
    return names;
}

QCW_PLUGIN_IMPLEMENT(SuExecutablesViewCreator, SuRunViewTypes::Executables)

QT_END_NAMESPACE
