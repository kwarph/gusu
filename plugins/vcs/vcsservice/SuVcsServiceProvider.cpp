// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuVcsServiceProvider.h"

#include "PluginInfo.h"
#include "SuVcsColorsPreferencesPage.h"
#include "SuVcsPreferencesPage.h"
#include "SuVcsService.h"
#include "SuVcsServiceImpl.h"
#include "SuServices.h"

#include <QcwPreferencesManager.h>

#include <memory>

QT_BEGIN_NAMESPACE

QString SuVcsServiceProvider::category() const
{
    return SuService::Category;
}

void SuVcsServiceProvider::doRegisterContributions()
{
    auto implementation = std::make_unique<SuVcsServiceImpl>();
    SuVcsServiceImpl* service = implementation.get();
    SuServices::add<SuVcsService>(std::move(implementation));

    if (!preferencesManager->getPage(QStringLiteral("vcs/git")))
    {
        auto* page = new SuVcsPreferencesPage;
        if (!preferencesManager->registerPage(page))
        {
            delete page;
        }
    }

    if (!preferencesManager->getPage(QStringLiteral("appearance/version-control")))
    {
        auto* page = new SuVcsColorsPreferencesPage;
        if (!preferencesManager->registerPage(page))
        {
            delete page;
        }
    }
}

QCW_PLUGIN_IMPLEMENT(SuVcsServiceProvider, "gusu.SuVcsService")

QT_END_NAMESPACE
