// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuVcsProjectDecoration.h"

#include "SuProjectModel.h"
#include "SuServices.h"
#include "SuVcsService.h"

#include <QDir>
#include <QHash>

QT_BEGIN_NAMESPACE

SuVcsProjectDecoration::SuVcsProjectDecoration(SuProjectModel* model, SuVcsService* service, QObject* parent) :
    QObject { parent }, mModel { model }, mService { service ? service : SuServices::get<SuVcsService>() }
{
    if (!mModel || !mService)
    {
        return;
    }

    QObject::connect(mService, &SuVcsService::repositoryStatusChanged, this, [this](const SuVcsRepositoryStatus& status)
    {
        applyStatus(status);
    });
    QObject::connect(mService, &SuVcsService::repositoryRemoved, this, [this](const QString& root)
    {
        clearRepository(root);
    });
    QObject::connect(mService, &SuVcsService::repositoriesChanged, this, [this]()
    {
        applySnapshot();
    });
    QObject::connect(mModel, &SuProjectModel::watchedDirectoryChanged, this, [this](const QString& path)
    {
        mService->requestRefresh(path);
    });

    applySnapshot();
}

SuVcsProjectDecoration::~SuVcsProjectDecoration() = default;

void SuVcsProjectDecoration::applyStatus(const SuVcsRepositoryStatus& status)
{
    if (!mModel || !mService)
    {
        return;
    }

    const QString root = QDir::cleanPath(status.root);
    if (root.isEmpty())
    {
        return;
    }

    QHash<QString, SuVcsStatus> statuses;
    statuses.reserve(status.files.size());
    for (const SuVcsFileStatus& file : status.files)
    {
        QString relative = file.path;
        while (relative.endsWith(QLatin1Char('/')))
        {
            relative.chop(1);
        }
        if (relative.isEmpty())
        {
            continue;
        }

        const QString absolute = QDir::cleanPath(QDir { root }.absoluteFilePath(relative));
        const SuVcsStatus summary = file.summary();
        if (summary != SuVcsStatus::Untouched)
        {
            statuses.insert(absolute, summary);
        }
    }

    mModel->setVcsStatuses(root, statuses);
    mModel->setVcsBranch(root, status.branch, status.ahead, status.behind);
    mAppliedRoots.insert(root);
}

void SuVcsProjectDecoration::applySnapshot()
{
    if (!mModel || !mService)
    {
        return;
    }

    QSet<QString> liveRoots;
    for (const SuVcsRepository& repository : mService->repositories())
    {
        liveRoots.insert(QDir::cleanPath(repository.root));
    }

    const QSet<QString> applied = mAppliedRoots;
    for (const QString& root : applied)
    {
        if (!liveRoots.contains(root))
        {
            clearRepository(root);
        }
    }

    for (const SuVcsRepositoryStatus& status : mService->repositoryStatuses())
    {
        applyStatus(status);
    }
}

void SuVcsProjectDecoration::clearRepository(const QString& root)
{
    if (!mModel)
    {
        return;
    }

    const QString cleaned = QDir::cleanPath(root);
    if (cleaned.isEmpty())
    {
        return;
    }

    mModel->setVcsStatuses(cleaned, {});
    mModel->setVcsBranch(cleaned, {});
    mAppliedRoots.remove(cleaned);
}

QT_END_NAMESPACE
