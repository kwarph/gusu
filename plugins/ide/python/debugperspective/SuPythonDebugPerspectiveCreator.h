// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <QcwPerspectiveCreator.h>
#include <QcwPluginTemplate.h>

QT_BEGIN_NAMESPACE

class SuPythonDebugPerspectiveCreator : public QcwPerspectiveCreator
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID "org.qcw.QcwPerspectiveCreator" FILE "gspythondebugperspective.json")
    Q_INTERFACES(QcwPerspectiveCreator)
    QCW_PLUGIN_INTERFACE

public:
    QIcon defaultPerspectiveIcon() const override;

    QString defaultName() const override;

    //    QStringList defaultActionSetIds() const override;

protected:
    QcwPerspective* doCreate(QcwWindow* window) override;
};

QT_END_NAMESPACE
