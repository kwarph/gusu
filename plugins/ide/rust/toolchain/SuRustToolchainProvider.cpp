// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuRustToolchainProvider.h"

#include "PluginInfo.h"
#include "SuRustToolchainPreferencesPage.h"
#include "SuDebuggerPreferencesPage.h"
#include "SuDebuggerProjectPreferencesPage.h"
#include "SuDebuggerScanner.h"
#include "SuProject.h"
#include "SuProjectCreator.h"
#include "SuProjectPreferences.h"

#include <QcwPluginManager.h>
#include <QcwPreferencesManager.h>

QT_BEGIN_NAMESPACE

QCW_PLUGIN_IMPLEMENT(SuRustToolchainProvider, "gusu.SuRustToolchainProvider")

SuToolchainDescriptor SuRustToolchainProvider::descriptor() const
{
    SuToolchainDescriptor descriptor;
    descriptor.id = QStringLiteral("rust");
    descriptor.displayName = tr("Rust");
    descriptor.languageId = QStringLiteral("rust");

    SuBuildToolSpec rustc;
    rustc.id = QStringLiteral("rustc");
    rustc.label = tr("rustc executable:");
    rustc.description = tr("Optional explicit rustc; rustup's default toolchain is used when empty.");
    rustc.executableNames = { QStringLiteral("rustc") };
    rustc.environmentVariable = QStringLiteral("RUSTC");
    rustc.required = false;

    descriptor.tools = { rustc };
    return descriptor;
}

void SuRustToolchainProvider::doRegisterContributions()
{
    const QString toolchainGroup = QStringLiteral("rust/build/toolchains");
    if (!preferencesManager->getPage(toolchainGroup))
    {
        auto* page = new SuRustToolchainPreferencesPage { toolchainGroup };
        if (!preferencesManager->registerPage(page))
        {
            delete page;
        }
    }

    if (!preferencesManager->getPage(QStringLiteral("rust/build/debugger")))
    {
        auto* debuggerPage = new SuDebuggerPreferencesPage { QStringLiteral("rust"),
                                                            SuDebuggerScanner::standardKinds(),
                                                            QStringLiteral("rust/build/debugger") };
        if (!preferencesManager->registerPage(debuggerPage))
        {
            delete debuggerPage;
        }
    }

    SuProjectPreferences::registerPage(
        QStringLiteral("rust/build/debugger"),
        [](SuProject* project, QWidget* parent) -> QcwPreferencesPage*
    {
        auto* creator = pluginManager->getPluginT<SuProjectCreator>(project->type());
        if (!creator || creator->toolchainProviderId() != QStringLiteral("rust"))
        {
            return nullptr;
        }
        return new SuDebuggerProjectPreferencesPage { QStringLiteral("rust"), QStringLiteral("rust/build/debugger"),
                                                      parent };
    });
}

QT_END_NAMESPACE
