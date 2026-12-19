// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuSearchServiceProvider.h"
#include "PluginInfo.h"

#include "SuServices.h"
#include "SuSearchResultsServiceImpl.h"
#include "SuFindInFilesServiceImpl.h"

QT_BEGIN_NAMESPACE

void SuSearchServiceProvider::doRegisterContributions()
{
    SuServices::add<SuSearchResultsService>(std::make_unique<SuSearchResultsServiceImpl>());
    SuServices::add<SuFindInFilesService>(std::make_unique<SuFindInFilesServiceImpl>());
}

QCW_PLUGIN_IMPLEMENT(SuSearchServiceProvider, "gusu.SuSearchResultsService")

QT_END_NAMESPACE
