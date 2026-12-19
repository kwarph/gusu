// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuCppProjectCreator.h"

#include <QcwPluginTemplate.h>

QT_BEGIN_NAMESPACE

class SuCppCMakeProjectCreator : public SuCppProjectCreator
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID "org.gusu.SuProjectCreator" FILE "gscppcmakeproject.json")
    Q_INTERFACES(SuProjectCreator)
    QCW_PLUGIN_INTERFACE

public:
    QString typeDisplayText() const override
    {
        return QStringLiteral("C/C++ CMake");
    }

    bool validate(const QString& name, const QString& location, QString* error = nullptr) const override;

    QString buildSystemId() const override
    {
        return QStringLiteral("cmake");
    }

protected:
    bool hasExistingProject(const QString& location) const override;
    bool validateAddition(const QString& name, const QString& location, QString* error = nullptr) const override;
    bool validateExisting(const SuProjectContext& context, QString* error = nullptr) const override;
    bool postCreate(SuProject* project, QString* error = nullptr) override;
};

QT_END_NAMESPACE
