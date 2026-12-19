// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuToolchainProvider.h"

#include <QcwPlugin.h>
#include <QcwPluginTemplate.h>

QT_BEGIN_NAMESPACE

/**
 * @class SuCppToolchainProvider
 * @brief The C/C++ toolchain provider and its preferences page.
 *
 * @details It contributes the cc/c++ tool specs and the toolchain-file/sysroot/target
 * options. CMake and Meson adapters consume the resolved request.tools; the provider itself
 * does not know which build system is in use.
 */
class SuCppToolchainProvider : public QcwPlugin, public SuToolchainProvider
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID "org.gusu.SuToolchainProvider" FILE "gscpptoolchain.json")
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
