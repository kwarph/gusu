// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuCppSupport.h"
#include "SuCppFileHeaderPreferencesPage.h"
#include "SuDebuggerPreferencesPage.h"
#include "SuDebuggerProjectPreferencesPage.h"
#include "SuDebuggerScanner.h"
#include "SuProject.h"
#include "SuProjectCreator.h"
#include "SuProjectPreferences.h"
#include "SuCppFileNamingPreferencesPage.h"
#include "SuCppOutlinePreferencesPage.h"
#include "SuCppTemplatesPreferencesPage.h"
#include "PluginInfo.h"

#include <QcwPluginManager.h>
#include <QcwPreferencesManager.h>

QT_BEGIN_NAMESPACE

QCW_PLUGIN_IMPLEMENT(SuCppSupport, "gusu.SuCppSupport")

void SuCppSupport::doRegisterContributions()
{
    if (!preferencesManager->getPage(QStringLiteral("cpp/build/debugger")))
    {
        auto* debuggerPage = new SuDebuggerPreferencesPage { QStringLiteral("cpp"),
                                                            SuDebuggerScanner::standardKinds(),
                                                            QStringLiteral("cpp/build/debugger") };
        if (!preferencesManager->registerPage(debuggerPage))
        {
            delete debuggerPage;
        }
    }

    // The project page only chooses which machine-wide debugger this project uses.
    SuProjectPreferences::registerPage(
        QStringLiteral("cpp/build/debugger"),
        [](SuProject* project, QWidget* parent) -> QcwPreferencesPage*
    {
        auto* creator = pluginManager->getPluginT<SuProjectCreator>(project->type());
        if (!creator || creator->toolchainProviderId() != QStringLiteral("cpp"))
        {
            return nullptr;
        }
        return new SuDebuggerProjectPreferencesPage { QStringLiteral("cpp"), QStringLiteral("cpp/build/debugger"),
                                                      parent };
    });

    if (!preferencesManager->getPage(QStringLiteral("cpp/file-templates")))
    {
        auto* templatesPage = new SuCppTemplatesPreferencesPage;
        if (!preferencesManager->registerPage(templatesPage))
        {
            delete templatesPage;
        }
    }

    if (!preferencesManager->getPage(QStringLiteral("cpp/file-naming")))
    {
        auto* namingPage = new SuCppFileNamingPreferencesPage;
        if (!preferencesManager->registerPage(namingPage))
        {
            delete namingPage;
        }
    }

    if (!preferencesManager->getPage(QStringLiteral("cpp/file-header")))
    {
        auto* headerPage = new SuCppFileHeaderPreferencesPage;
        if (!preferencesManager->registerPage(headerPage))
        {
            delete headerPage;
        }
    }

    if (!preferencesManager->getPage(QStringLiteral("cpp/outline")))
    {
        auto* outlinePage = new SuCppOutlinePreferencesPage;
        if (!preferencesManager->registerPage(outlinePage))
        {
            delete outlinePage;
        }
    }
}

QT_END_NAMESPACE
