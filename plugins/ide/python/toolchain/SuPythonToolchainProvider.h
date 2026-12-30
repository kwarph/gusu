// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuToolchainProvider.h"

#include <QcwPlugin.h>
#include <QcwPluginTemplate.h>

QT_BEGIN_NAMESPACE

/// Python toolchain provider: interpreter entries and the machine-wide interpreter list.
class SuPythonToolchainProvider : public QcwPlugin, public SuToolchainProvider
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID "org.gusu.SuToolchainProvider" FILE "gspythontoolchain.json")
    Q_INTERFACES(SuToolchainProvider)
    QCW_PLUGIN_INTERFACE

public:
    QString category() const override
    {
        return SuToolchainProvider::Category;
    }

    SuToolchainDescriptor descriptor() const override;
    void doRegisterContributions() override;
};

QT_END_NAMESPACE
