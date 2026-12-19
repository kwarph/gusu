// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuDebugServiceProvider.h"

#include "PluginInfo.h"
#include "SuDebugServiceImpl.h"
#include "SuServices.h"

#include <memory>

QT_BEGIN_NAMESPACE

QString SuDebugServiceProvider::category() const
{
    return QStringLiteral("DebugService");
}

void SuDebugServiceProvider::doRegisterContributions()
{
    SuServices::add<SuDebugService>(std::make_unique<SuDebugServiceImpl>());
}

QCW_PLUGIN_IMPLEMENT(SuDebugServiceProvider, "gusu.SuDebugService")

QT_END_NAMESPACE
