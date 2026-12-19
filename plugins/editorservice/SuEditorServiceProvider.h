// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <QcwPlugin.h>
#include <QcwPluginTemplate.h>

QT_BEGIN_NAMESPACE

class SuEditorServiceProvider : public QcwPlugin
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID "org.qcw.QcwPlugin" FILE "gseditorservice.json")
    QCW_PLUGIN_INTERFACE

public:
    QString category() const override;

protected:
    void doRegisterContributions() override;
};

QT_END_NAMESPACE
