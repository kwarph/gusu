// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <QcwPlugin.h>
#include <QcwPluginTemplate.h>

#include <QString>

#include <memory>

QT_BEGIN_NAMESPACE

class SuRustAnalyzerProblemsConnector;

/**
 * @class SuRustAnalyzerServiceProvider
 * @brief Registers the rust-analyzer language service and its Problems connector.
 *
 * @details A language plugin, not an IDE profile plugin: any editor of the Rust language can
 * consume the service. It is registered Eager under SuLanguageIds::Rust, so it exists before
 * the first window; start() only reads settings and hooks project lifecycle, and no
 * rust-analyzer process starts until a .rs document asks for diagnostics.
 */
class SuRustAnalyzerServiceProvider : public QcwPlugin
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID "org.qcw.QcwPlugin" FILE "gsrustanalyzer.json")
    QCW_PLUGIN_INTERFACE

public:
    QString category() const override;

protected:
    void doRegisterContributions() override;

private:
    std::unique_ptr<SuRustAnalyzerProblemsConnector> mConnector;
};

QT_END_NAMESPACE
