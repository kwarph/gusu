// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <QcwPlugin.h>
#include <QcwPluginTemplate.h>

#include <QString>

#include <memory>

QT_BEGIN_NAMESPACE

class SuClangdProblemsConnector;

/**
 * @class SuClangdServiceProvider
 * @brief Registers the clangd language service and its Problems connector.
 *
 * @details A language plugin, not an IDE profile plugin: it contributes a language service
 * that any editor of the C/C++ language can consume. The service is registered Eager, so it
 * exists before the first window; start() only reads settings and hooks project lifecycle,
 * and no clangd process starts until a C++ document asks for diagnostics.
 */
class SuClangdServiceProvider : public QcwPlugin
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID "org.qcw.QcwPlugin" FILE "gscppclangd.json")
    QCW_PLUGIN_INTERFACE

public:
    QString category() const override;

protected:
    void doRegisterContributions() override;

private:
    std::unique_ptr<SuClangdProblemsConnector> mConnector;
};

QT_END_NAMESPACE
