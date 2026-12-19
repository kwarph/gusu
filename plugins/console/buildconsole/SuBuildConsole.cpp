// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuBuildConsole.h"

#include "SuBuildService.h"

#include "SuIconNames.h"
#include "SuIcons.h"
#include "SuServices.h"

#include <QAction>
#include <QColor>
#include <QShowEvent>
#include <QTimer>

QT_BEGIN_NAMESPACE

namespace
{
/// The Run console's active-process red; the two consoles use the same affordance.
const QColor StopColor { 0xe5, 0x48, 0x4d };
} // namespace

SuBuildConsole::SuBuildConsole(QWidget* parent) :
    SuConsole { parent }
{
    // The view is constructed before the perspective puts it into a tab, so owningWindow()
    // is not available yet. Try again once the event loop has attached it; showEvent() is a
    // second opportunity for a view opened later.
    QTimer::singleShot(0, this, [this]
    {
        attachToBuildService();
    });
}

SuBuildConsole::~SuBuildConsole()
{
    for (const auto& connection : std::as_const(mConnections))
    {
        disconnect(connection);
    }
}

void SuBuildConsole::showEvent(QShowEvent* event)
{
    SuConsole::showEvent(event);
    attachToBuildService();
}

void SuBuildConsole::setBuildStopState(bool running)
{
    setStopEnabled(running);
    if (auto* action = findChild<QAction*>(QStringLiteral("consoleStop")))
    {
        action->setIcon(running ? SuIcons::icon(SuIconNames::Stop, StopColor) : SuIcons::icon(SuIconNames::Stop));
    }
}

void SuBuildConsole::attachToBuildService()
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

    mConnections.append(QObject::connect(this, &SuConsole::stopRequested, this, [this]()
    {
        if (!mBuildService || mActiveBuildId.isEmpty())
        {
            return;
        }

        mBuildService->cancel(mActiveBuildId);
        // The state signal normally follows immediately; disabling here also prevents a second
        // click while the cancellation is in flight.
        setBuildStopState(false);
    }));

    mConnections.append(QObject::connect(mBuildService, &SuBuildService::stateChanged, this,
                                         [this](const QString&, const QString& buildId, SuBuildState state)
    {
        // A new build replaces the previous output instead of growing an unbounded session log.
        if (state == SuBuildState::Preparing)
        {
            clear();
        }

        const bool running = state == SuBuildState::Queued || state == SuBuildState::Preparing ||
                             state == SuBuildState::Configuring || state == SuBuildState::Building ||
                             state == SuBuildState::Cleaning || state == SuBuildState::Installing;
        if (running && !buildId.isEmpty())
        {
            mActiveBuildId = buildId;
            setBuildStopState(true);
        }
        else
        {
            mActiveBuildId.clear();
            setBuildStopState(false);
        }
    }));

    mConnections.append(QObject::connect(mBuildService, &SuBuildService::output, this,
                                         [this](const SuBuildOutput& output)
    {
        append(output.text);
    }));

    // A rejected request never reaches stateChanged()/finished(), so without this connection the
    // console would keep the previous build's output and look as if the Build action did nothing.
    mConnections.append(QObject::connect(mBuildService, &SuBuildService::errorOccurred, this,
                                         [this](const QString&, const QString& message)
    {
        append(tr("\n[build not started]\n%1\n").arg(message));
    }));

    mConnections.append(QObject::connect(mBuildService, &SuBuildService::finished, this,
                                         [this](const SuBuildResult& result)
    {
        mActiveBuildId.clear();
        setBuildStopState(false);
        append(result.success  ? tr("\n[build succeeded]\n") :
               result.canceled ? tr("\n[build canceled]\n") :
                                 tr("\n[build failed]\n"));
    }));
}

QT_END_NAMESPACE
