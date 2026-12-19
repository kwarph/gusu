// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <QcwPlugin.h>
#include <QcwPluginTemplate.h>

QT_BEGIN_NAMESPACE

class SuSearchServiceProvider : public QcwPlugin
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID "org.qcw.QcwPlugin" FILE "gssearchservice.json")
    QCW_PLUGIN_INTERFACE

public:
    static constexpr QLatin1String Category { "SearchService" };

    QString category() const override
    {
        return Category;
    }

protected:
    void doRegisterContributions() override;
};

QT_END_NAMESPACE
