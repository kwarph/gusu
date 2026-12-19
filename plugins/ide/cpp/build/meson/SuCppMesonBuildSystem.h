// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuBuildSystem.h"

#include <QcwPlugin.h>
#include <QcwPluginTemplate.h>

#include <memory>

QT_BEGIN_NAMESPACE

/**
 * @class SuCppMesonBuildSystem
 * @brief The Meson build-system adapter for C/C++ projects.
 *
 * @details Configure runs `meson setup` (with `--reconfigure` for an existing build directory),
 * build and clean use `meson compile`, install uses `meson install --no-rebuild`. Targets and
 * registered tests come from Meson's JSON introspection files, the replacement for CMake's File
 * API and CTest metadata in this adapter.
 */
class SuCppMesonBuildSystem : public QcwPlugin, public SuBuildSystem
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID "org.gusu.SuBuildSystem" FILE "gscppmesonbuildsystem.json")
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
    bool invalidateConfiguration(const SuBuildRequest& request, QString* reason = nullptr) override;
    QList<SuBuildCommand> configureCommands(const SuBuildRequest& request) const override;
    QList<SuBuildCommand> buildCommands(const SuBuildRequest& request) const override;
    QList<SuBuildCommand> cleanCommands(const SuBuildRequest& request) const override;
    QList<SuBuildCommand> installCommands(const SuBuildRequest& request) const override;
    bool isConfigured(const SuBuildRequest& request) const override;
    QList<SuBuildArtifact> artifacts(const SuBuildRequest& request) const override;
    QHash<QString, QStringList> testExecutables(const SuBuildRequest& request) const override;
    QList<SuBuildTarget> targets(const SuBuildRequest& request) const override;
    std::unique_ptr<SuBuildDiagnosticParser> createDiagnosticParser(const SuBuildRequest& request) const override;
};

QT_END_NAMESPACE
