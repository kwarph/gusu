// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuPythonAnalyzerServiceProvider.h"

#include "PluginInfo.h"
#include "SuLanguageIds.h"
#include "SuLanguageService.h"
#include "SuPythonAnalyzerPreferencesPage.h"
#include "SuPythonAnalyzerProblemsConnector.h"
#include "SuPythonAnalyzerService.h"
#include "SuServices.h"

#include <QcwPreferencesManager.h>

QT_BEGIN_NAMESPACE

QString SuPythonAnalyzerServiceProvider::category() const
{
    return QStringLiteral("LanguageService");
}

void SuPythonAnalyzerServiceProvider::doRegisterContributions()
{
    auto service = std::make_unique<SuPythonAnalyzerService>();
    SuPythonAnalyzerService* rawService = service.get();
    mConnector = std::make_unique<SuPythonAnalyzerProblemsConnector>(rawService, this);
    SuServices::add<SuLanguageService>(QString { SuLanguageIds::Python }, std::move(service));

    if (!preferencesManager->getPage(QStringLiteral("lsp/python/tools")))
    {
        auto* page = new SuPythonAnalyzerPreferencesPage;
        if (!preferencesManager->registerPage(page))
        {
            delete page;
        }
    }
}

QCW_PLUGIN_IMPLEMENT(SuPythonAnalyzerServiceProvider, "gusu.SuPythonAnalyzer")

QT_END_NAMESPACE
