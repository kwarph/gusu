// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuBuildOutputParser.h"
#include "SuBuildSystem.h"

#include <QcwPlugin.h>

#include <memory>

/// A build-system adapter for tests: one shell command that prints a diagnostic and fails.
class FakeBuildSystem : public QcwPlugin, public SuBuildSystem
{
    Q_OBJECT
    Q_INTERFACES(SuBuildSystem)

public:
    /// Lets a test exercise a Rust (or another) toolchain provider.
    QString defaultToolchainId { QStringLiteral("cpp") };

    /// Makes the descriptor's CMake tool required, so a request without it is rejected in the
    /// build preflight (the missing-tool path the Build console reports).
    bool requiredTool { false };

    /// When set, configure/build/clean/install succeed and append their phase name to this file
    /// instead of failing with a diagnostic; the steps tests order user steps around them.
    QString successLogPath;

    /// Empty keeps the core `<project>/build/<id>` default; a test can return the project
    /// directory here to exercise a source-tree adapter (plain Make).
    QString defaultBuildDirectoryOverride;

    /// False models Make/Cargo: the descriptor reports no configure step and configureCommands
    /// returns nothing.
    bool hasConfigureStep { true };

    /// Non-empty makes the manager's adapter-validation step reject the request.
    QString validationError;

    /// Project names passed to buildCommands(), in call order.
    mutable QStringList buildRequests;

    /// When positive, Build runs a successful command that sleeps this many milliseconds. Used
    /// to hold a build active while another request tries to start.
    int slowBuildMs { 0 };

private:
    SuBuildCommand logCommand(const SuBuildRequest& request, const QString& phase) const
    {
        SuBuildCommand command;
        command.program = QStringLiteral("/bin/sh");
        command.workingDirectory = request.projectDirectory;
        command.arguments = { QStringLiteral("-c"),
                              QStringLiteral("printf '%1\\n' >> '%2'").arg(phase, successLogPath) };
        return command;
    }

public:
    QString category() const override
    {
        return QStringLiteral("BuildSystem");
    }

    QString type() const override
    {
        return QStringLiteral("gusu.TestBuildSystem");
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
        return QStringLiteral("Test build system");
    }

    QString details() const override
    {
        return {};
    }

    QString buildSystemId() const override
    {
        return QStringLiteral("testbuild");
    }

    QList<SuBuildCommand> configureCommands(const SuBuildRequest& request) const override
    {
        if (!hasConfigureStep)
        {
            return {};
        }
        if (!successLogPath.isEmpty())
        {
            // Every phase logs itself, so a step-order test can see the whole sequence.
            return { logCommand(request, QStringLiteral("configure")) };
        }

        // Only an explicit Configure action runs a command here; Build/Rebuild keep the old
        // behavior of going straight to the fake build command.
        if (request.action != SuBuildAction::Configure)
        {
            return {};
        }

        SuBuildCommand command;
        command.program = QStringLiteral("/bin/sh");
        command.arguments = { QStringLiteral("-c"), QStringLiteral("printf 'configure ok\\n'") };
        command.workingDirectory = request.projectDirectory;
        return { command };
    }

    QList<SuBuildCommand> buildCommands(const SuBuildRequest& request) const override
    {
        buildRequests.append(request.projectName);
        if (slowBuildMs > 0)
        {
            SuBuildCommand command;
            command.program = QStringLiteral("/bin/sh");
            command.workingDirectory = request.projectDirectory;
            command.arguments = { QStringLiteral("-c"),
                                  QStringLiteral("sleep %1").arg(QString::number(slowBuildMs / 1000.0, 'f', 3)) };
            return { command };
        }
        if (!successLogPath.isEmpty())
        {
            return { logCommand(request, QStringLiteral("build")) };
        }
        SuBuildCommand command;
        command.program = QStringLiteral("/bin/sh");
        command.workingDirectory = request.projectDirectory;
        command.arguments = { QStringLiteral("-c"),
                              QStringLiteral("printf 'main.cpp:2:3: error: boom\\n'; printf 'raw out\\n'; exit 1") };
        return { command };
    }

    QList<SuBuildCommand> cleanCommands(const SuBuildRequest& request) const override
    {
        return successLogPath.isEmpty() ? QList<SuBuildCommand> {} :
                                          QList<SuBuildCommand> { logCommand(request, QStringLiteral("clean")) };
    }

    QList<SuBuildCommand> installCommands(const SuBuildRequest& request) const override
    {
        return successLogPath.isEmpty() ? QList<SuBuildCommand> {} :
                                          QList<SuBuildCommand> { logCommand(request, QStringLiteral("install")) };
    }

    bool isConfigured(const SuBuildRequest&) const override
    {
        return true;
    }

    QString defaultBuildDirectory(const QString&, const QString&) const override
    {
        return defaultBuildDirectoryOverride;
    }

    bool validate(const SuBuildRequest&, QString* error) const override
    {
        if (error)
        {
            *error = validationError;
        }
        return validationError.isEmpty();
    }

    SuBuildSystemDescriptor descriptor() const override
    {
        SuBuildSystemDescriptor descriptor;
        descriptor.id = buildSystemId();
        descriptor.displayName = QStringLiteral("Test build system");
        descriptor.defaultToolchainId = defaultToolchainId;
        descriptor.hasConfigureStep = hasConfigureStep;

        SuBuildSettingField parallelJobs;
        parallelJobs.key = QStringLiteral("parallelJobs");
        parallelJobs.label = QStringLiteral("Parallel jobs");
        parallelJobs.kind = SuBuildSettingKind::Integer;
        parallelJobs.defaultValue = 0;

        SuBuildSettingField buildArguments;
        buildArguments.key = QStringLiteral("buildArguments");
        buildArguments.label = QStringLiteral("Extra build arguments");
        buildArguments.kind = SuBuildSettingKind::StringList;

        SuBuildSettingField defaultToolchain;
        defaultToolchain.key = QStringLiteral("defaultToolchain");
        defaultToolchain.label = QStringLiteral("Default tool chain");
        defaultToolchain.kind = SuBuildSettingKind::ToolchainChoice;
        defaultToolchain.toolchainProviderId = QStringLiteral("cpp");

        SuBuildSettingField flag;
        flag.key = QStringLiteral("testFlag");
        flag.label = QStringLiteral("Test flag");
        flag.toolTip = QStringLiteral("A boolean field for the project page test.");
        flag.kind = SuBuildSettingKind::Boolean;
        flag.defaultValue = true;

        SuBuildSettingField choice;
        choice.key = QStringLiteral("testChoice");
        choice.label = QStringLiteral("Test choice");
        choice.toolTip = QStringLiteral("A choice field for the project page test.");
        choice.kind = SuBuildSettingKind::Choice;
        choice.defaultValue = QStringLiteral("a");
        choice.choices = { QStringLiteral("a"), QStringLiteral("b") };

        SuBuildToolSpec cmake;
        cmake.id = QStringLiteral("cmake");
        cmake.label = QStringLiteral("CMake");
        cmake.executableNames = { QStringLiteral("cmake") };
        cmake.required = requiredTool;

        descriptor.tools = { cmake };
        descriptor.options = { parallelJobs, buildArguments, defaultToolchain, flag, choice };
        return descriptor;
    }

    std::unique_ptr<SuBuildDiagnosticParser> createDiagnosticParser(const SuBuildRequest& request) const override
    {
        return std::make_unique<SuBuildOutputParser>(request.projectDirectory);
    }
};
