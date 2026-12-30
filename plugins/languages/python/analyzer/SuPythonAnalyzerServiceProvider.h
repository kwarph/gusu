// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <QcwPlugin.h>
#include <QcwPluginTemplate.h>

#include <memory>

QT_BEGIN_NAMESPACE

class SuPythonAnalyzerProblemsConnector;
class QcwPreferencesManager;

/// Registers the Python language service and its preferences page.
class SuPythonAnalyzerServiceProvider : public QcwPlugin
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID "org.qcw.QcwPlugin" FILE "gspythonanalyzer.json")
    QCW_PLUGIN_INTERFACE

public:
    QString category() const override;
    void doRegisterContributions() override;

private:
    std::unique_ptr<SuPythonAnalyzerProblemsConnector> mConnector;
};

QT_END_NAMESPACE
