// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuBuildSystem.h"

#include <QcwPlugin.h>
#include <QcwPluginTemplate.h>

QT_BEGIN_NAMESPACE

/// Python's build-system adapter: no compile phase, script artifacts with an interpreter runner.
class SuPythonBuildSystem : public QcwPlugin, public SuBuildSystem
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID "org.gusu.SuBuildSystem" FILE "gspythonbuild.json")
    Q_INTERFACES(SuBuildSystem)
    QCW_PLUGIN_INTERFACE

public:
    QString category() const override
    {
        return SuBuildSystem::Category;
    }

    QString buildSystemId() const override;
    SuBuildSystemDescriptor descriptor() const override;
    void doRegisterContributions() override;

    QList<SuBuildCommand> configureCommands(const SuBuildRequest& request) const override;
    QList<SuBuildCommand> buildCommands(const SuBuildRequest& request) const override;
    QList<SuBuildCommand> cleanCommands(const SuBuildRequest& request) const override;
    QList<SuBuildCommand> installCommands(const SuBuildRequest& request) const override;
    bool validate(const SuBuildRequest& request, QString* error = nullptr) const override;
    QString defaultBuildDirectory(const QString& projectDirectory, const QString& configurationId) const override;
    QList<SuBuildArtifact> artifacts(const SuBuildRequest& request) const override;
    bool artifactsAreAuthoritative() const override
    {
        return true;
    }
};

QT_END_NAMESPACE
