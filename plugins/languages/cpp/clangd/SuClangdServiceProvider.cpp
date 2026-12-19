// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuClangdServiceProvider.h"

#include "PluginInfo.h"
#include "SuClangdPreferencesPage.h"
#include "SuClangdProblemsConnector.h"
#include "SuClangdService.h"
#include "SuLanguageIds.h"
#include "SuLanguageService.h"
#include "SuServices.h"

#include <QcwPreferencesManager.h>

QT_BEGIN_NAMESPACE

QString SuClangdServiceProvider::category() const
{
    return QStringLiteral("LanguageService");
}

void SuClangdServiceProvider::doRegisterContributions()
{
    auto service = std::make_unique<SuClangdService>();
    SuClangdService* rawService = service.get();

    mConnector = std::make_unique<SuClangdProblemsConnector>(rawService, this);
    SuServices::add<SuLanguageService>(QString { SuLanguageIds::Cpp }, std::move(service));

    if (!preferencesManager->getPage(QStringLiteral("lsp/cpp/clangd")))
    {
        auto* page = new SuClangdPreferencesPage;
        if (!preferencesManager->registerPage(page))
        {
            delete page;
        }
    }
}

QCW_PLUGIN_IMPLEMENT(SuClangdServiceProvider, "gusu.SuCppClangd")

QT_END_NAMESPACE
