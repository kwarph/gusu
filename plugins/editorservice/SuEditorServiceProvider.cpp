// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuEditorServiceProvider.h"
#include "SuEditorService.h"
#include "SuServices.h"
#include "SuVcsEditorDecoration.h"
#include "SuEditorAppearancePreferencesPage.h"
#include "SuEditorPreferencesPage.h"
#include "SuProjectEncodingPreferencesPage.h"
#include "SuProjectPreferences.h"
#include "PluginInfo.h"

#include <QTimer>

#include <QcwPreferencesManager.h>

QT_BEGIN_NAMESPACE

QString SuEditorServiceProvider::category() const
{
    return SuService::Category;
}

void SuEditorServiceProvider::doRegisterContributions()
{
    if (!preferencesManager->getPage(QStringLiteral("editor")))
    {
        auto* page = new SuEditorPreferencesPage;
        if (!preferencesManager->registerPage(page))
        {
            delete page;
        }
    }

    if (!preferencesManager->getPage(QStringLiteral("appearance/editor")))
    {
        auto* page = new SuEditorAppearancePreferencesPage;
        if (!preferencesManager->registerPage(page))
        {
            delete page;
        }
    }

    SuServices::add<SuEditorService>(std::make_unique<SuEditorService>());

    SuProjectPreferences::registerPage(
        QStringLiteral("editor/encoding"),
        [](SuProject*, QWidget* parent) -> QcwPreferencesPage*
    {
        return new SuProjectEncodingPreferencesPage { parent };
    });

    // The VCS tab/line decoration is an editor-side connector: it consumes SuVcsService and
    // owns no VCS state. Create it after every eager service has started so the VCS service is
    // resolvable; a deployment without VCS leaves the connector inert.
    QTimer::singleShot(0, this, [this]()
    {
        new SuVcsEditorDecoration { nullptr, this };
    });
}

QCW_PLUGIN_IMPLEMENT(SuEditorServiceProvider, "gusu.SuEditorService")

QT_END_NAMESPACE
