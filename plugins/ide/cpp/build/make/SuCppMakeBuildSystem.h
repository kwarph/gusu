// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuBuildSystem.h"

#include <QcwPlugin.h>
#include <QcwPluginTemplate.h>

#include <memory>

QT_BEGIN_NAMESPACE

/**
 * @class SuCppMakeBuildSystem
 * @brief The plain-Make build-system adapter for C/C++ projects.
 *
 * @details Make has no built-in configure step and no build graph API. Build/clean/install run
 * `make` in the project directory (or in the configured build directory when that directory
 * contains a Makefile); targets come from a small Makefile reader; artifacts are the executable
 * files named by the usual output variables plus executables in the build/project root. There
 * is no test registry for plain Make, so no artifact is marked as a test.
 *
 * Configure normally does nothing. When `exportCompileCommands` is on and Bear is available,
 * an explicit Configure runs `bear -- make ...` to produce `compile_commands.json`; Build never
 * repeats that build.
 */
class SuCppMakeBuildSystem : public QcwPlugin, public SuBuildSystem
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID "org.gusu.SuBuildSystem" FILE "gscppmakebuildsystem.json")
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
    QString defaultBuildDirectory(const QString& projectDirectory, const QString& configurationId) const override;
    bool validate(const SuBuildRequest& request, QString* error = nullptr) const override;
    QList<SuBuildCommand> configureCommands(const SuBuildRequest& request) const override;
    QList<SuBuildCommand> buildCommands(const SuBuildRequest& request) const override;
    QList<SuBuildCommand> cleanCommands(const SuBuildRequest& request) const override;
    QList<SuBuildCommand> installCommands(const SuBuildRequest& request) const override;
    bool isConfigured(const SuBuildRequest& request) const override;
    QList<SuBuildArtifact> artifacts(const SuBuildRequest& request) const override;
    QList<SuBuildTarget> targets(const SuBuildRequest& request) const override;
    std::unique_ptr<SuBuildDiagnosticParser> createDiagnosticParser(const SuBuildRequest& request) const override;
};

QT_END_NAMESPACE
