// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuProject.h"
#include "SuProjectCreator.h"

#include <QDir>

/// A concrete creator for tests that need a project without loading a plugin.
class TestProjectCreator : public SuProjectCreator
{
    Q_OBJECT
    Q_INTERFACES(SuProjectCreator)

public:
    QString type() const override
    {
        return QStringLiteral("gusu.TestProject");
    }

    QString version() const override
    {
        return QStringLiteral("1.0.0");
    }

    QString provider() const override
    {
        return QStringLiteral("gusu tests");
    }

    QString updateTime() const override
    {
        return {};
    }

    QString description() const override
    {
        return QStringLiteral("Test project type");
    }

    QString details() const override
    {
        return {};
    }

    QString projectCategory() const override
    {
        return QStringLiteral("Test");
    }

    QString typeDisplayText() const override
    {
        return QStringLiteral("Test Project");
    }

    QString buildSystemId() const override
    {
        return QStringLiteral("testbuild");
    }

    SuProjectCreatingPanel* createCreatingPanel() override
    {
        return nullptr;
    }

protected:
    bool postCreate(SuProject* project, QString* error) override
    {
        if (QDir {}.mkpath(project->location()))
        {
            return true;
        }
        if (error)
        {
            *error = QStringLiteral("cannot create %1").arg(project->location());
        }
        return false;
    }
};
