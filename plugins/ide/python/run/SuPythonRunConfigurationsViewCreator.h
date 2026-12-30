// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <QcwPluginTemplate.h>
#include <QcwViewCreator.h>

QT_BEGIN_NAMESPACE

class SuPythonRunConfigurationsViewCreator : public QcwViewCreator
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID "org.qcw.QcwViewCreator" FILE "gspythonrun.json")
    Q_INTERFACES(QcwViewCreator)
    QCW_PLUGIN_INTERFACE

public:
    QString defaultWindowTitle() const override;
    QIcon defaultViewIcon() const override;

    bool singleInstancePerWindow() const override
    {
        return true;
    }

protected:
    QcwView* doCreate(QWidget* parent, const QList<QVariant>& args) override;
};

QT_END_NAMESPACE
