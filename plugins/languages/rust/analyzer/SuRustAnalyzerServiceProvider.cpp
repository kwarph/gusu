// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuRustAnalyzerServiceProvider.h"

#include "PluginInfo.h"
#include "SuLanguageIds.h"
#include "SuLanguageService.h"
#include "SuRustAnalyzerPreferencesPage.h"
#include "SuRustAnalyzerProblemsConnector.h"
#include "SuRustAnalyzerService.h"
#include "SuServices.h"

#include <QcwPreferencesManager.h>

QT_BEGIN_NAMESPACE

QString SuRustAnalyzerServiceProvider::category() const
{
    return QStringLiteral("LanguageService");
}

void SuRustAnalyzerServiceProvider::doRegisterContributions()
{
    auto service = std::make_unique<SuRustAnalyzerService>();
    SuRustAnalyzerService* rawService = service.get();

    mConnector = std::make_unique<SuRustAnalyzerProblemsConnector>(rawService, this);
    SuServices::add<SuLanguageService>(QString { SuLanguageIds::Rust }, std::move(service));

    if (!preferencesManager->getPage(QStringLiteral("lsp/rust/rust-analyzer")))
    {
        auto* page = new SuRustAnalyzerPreferencesPage;
        if (!preferencesManager->registerPage(page))
        {
            delete page;
        }
    }
}

QCW_PLUGIN_IMPLEMENT(SuRustAnalyzerServiceProvider, "gusu.SuRustAnalyzer")

QT_END_NAMESPACE
