// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuSqlServiceProvider.h"

#include "PluginInfo.h"
#include "SuLanguageIds.h"
#include "SuLanguageService.h"
#include "SuServices.h"
#include "SuSqlLanguageService.h"

QT_BEGIN_NAMESPACE

QString SuSqlServiceProvider::category() const
{
    return QStringLiteral("LanguageService");
}

void SuSqlServiceProvider::doRegisterContributions()
{
    auto service = std::make_unique<SuSqlLanguageService>();
    SuServices::add<SuLanguageService>(QString { SuLanguageIds::Sql }, std::move(service));
}

QCW_PLUGIN_IMPLEMENT(SuSqlServiceProvider, "gusu.SuSqlLanguage")

QT_END_NAMESPACE
