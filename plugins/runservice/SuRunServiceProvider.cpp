// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuRunServiceProvider.h"

#include "PluginInfo.h"
#include "SuRunServiceImpl.h"
#include "SuRunService.h"
#include "SuServices.h"

QT_BEGIN_NAMESPACE

QString SuRunServiceProvider::category() const
{
    return SuService::Category;
}

void SuRunServiceProvider::doRegisterContributions()
{
    SuServices::add<SuRunService>(std::make_unique<SuRunServiceImpl>());
}

QCW_PLUGIN_IMPLEMENT(SuRunServiceProvider, "gusu.SuRunService")

QT_END_NAMESPACE
