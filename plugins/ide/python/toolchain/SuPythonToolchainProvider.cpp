// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuPythonToolchainProvider.h"

#include "PluginInfo.h"
#include "SuPythonToolchainPreferencesPage.h"

#include <QcwPreferencesManager.h>

QT_BEGIN_NAMESPACE

QCW_PLUGIN_IMPLEMENT(SuPythonToolchainProvider, "gusu.SuPythonToolchainProvider")

SuToolchainDescriptor SuPythonToolchainProvider::descriptor() const
{
    SuToolchainDescriptor descriptor;
    descriptor.id = QStringLiteral("python");
    descriptor.displayName = tr("Python");
    descriptor.languageId = QStringLiteral("python");
    descriptor.entriesAreInterpreters = true;
    return descriptor;
}

void SuPythonToolchainProvider::doRegisterContributions()
{
    const QString group = QStringLiteral("python/toolchains");
    if (!preferencesManager->getPage(group))
    {
        auto* page = new SuPythonToolchainPreferencesPage { group };
        if (!preferencesManager->registerPage(page))
        {
            delete page;
        }
    }
}

QT_END_NAMESPACE
