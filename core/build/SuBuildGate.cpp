// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuBuildGate.h"

#include "SuBuildService.h"
#include "SuBuildSettings.h"
#include "SuBuildTypes.h"

#include <QUuid>

QT_BEGIN_NAMESPACE

namespace
{
bool isActiveState(SuBuildState state)
{
    switch (state)
    {
    case SuBuildState::Queued:
    case SuBuildState::Preparing:
    case SuBuildState::Configuring:
    case SuBuildState::Building:
    case SuBuildState::Cleaning:
    case SuBuildState::Installing:
        return true;
    case SuBuildState::Idle:
    case SuBuildState::Succeeded:
    case SuBuildState::Failed:
    case SuBuildState::Canceled:
        return false;
    }
    return false;
}
} // namespace

SuBuildGate::SuBuildGate(QObject* parent) :
    QObject { parent }
{
}

SuBuildGate::~SuBuildGate()
{
    cancel();
}

void SuBuildGate::setBuildService(SuBuildService* service)
{
    mService = service;
}

SuBuildService* SuBuildGate::buildService() const
{
    return mService;
}

bool SuBuildGate::buildBeforeLaunch(const QString& projectName, const QString& configurationId, Completion done)
{
    // Replacing a pending request is intentional: the user asked for another launch, so the old
    // completion must not start the previous executable when its build finishes.
    cancel();

    mDone = std::move(done);
    mProjectName = projectName;
    mBuildId.clear();

    if (!mService)
    {
        finish(false, tr("The build service is not available."));
        return false;
    }
    if (projectName.trimmed().isEmpty())
    {
        finish(false, tr("There is no project to build."));
        return false;
    }

    // The workspace default (or the project override) can turn the pre-launch build off; the
    // Run/Debug command then starts the executable from the previous build.
    if (!SuBuildSettings::buildBeforeRun(projectName))
    {
        finish(true, tr("Build before launch is disabled; starting with the existing build."));
        return true;
    }

    mFinishedConnection = connect(mService, &SuBuildService::finished, this, [this](const SuBuildResult& result)
    {
        if (!mDone || result.projectName != mProjectName)
        {
            return;
        }
        if (!mBuildId.isEmpty() && result.buildId != mBuildId)
        {
            return;
        }

        const bool success = result.success && !result.canceled;
        QString message = result.message;
        if (message.isEmpty())
        {
            message = success ? tr("Build finished.") : tr("The build failed.");
        }
        finish(success, message);
    });

    // Another job for the same project is already running: join it instead of canceling and
    // restarting it. The build id is unknown, so the completion accepts the project's result.
    if (isActiveState(mService->stateForProject(projectName)))
    {
        return true;
    }

    QString error;
    const SuBuildRequest request =
        mService->requestForProject(projectName, configurationId, SuBuildAction::Build, &error);
    if (!error.isEmpty())
    {
        finish(false, error);
        return false;
    }

    SuBuildRequest started = request;
    started.buildId = QUuid::createUuid().toString(QUuid::WithoutBraces);
    mBuildId = started.buildId;
    if (!mService->build(started, &error))
    {
        finish(false, error.isEmpty() ? tr("The build could not be started.") : error);
        return false;
    }

    return true;
}

void SuBuildGate::cancel()
{
    disconnectResult();
    mDone = nullptr;
    mProjectName.clear();
    mBuildId.clear();
}

void SuBuildGate::finish(bool success, const QString& message)
{
    Completion done = std::move(mDone);
    disconnectResult();
    mProjectName.clear();
    mBuildId.clear();
    if (done)
    {
        done(success, message);
    }
}

void SuBuildGate::disconnectResult()
{
    if (mFinishedConnection)
    {
        disconnect(mFinishedConnection);
        mFinishedConnection = {};
    }
}

QT_END_NAMESPACE
