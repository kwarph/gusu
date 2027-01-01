// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuBuildDescriptors.h"
#include "SuBuildDiagnosticParser.h"
#include "SuBuildTypes.h"

#include <QHash>
#include <QList>
#include <QLatin1String>
#include <QString>

#include <memory>

QT_BEGIN_NAMESPACE

/**
 * @class SuBuildSystem
 * @brief A build-system adapter: CMake, Meson, or a plain Make project.
 *
 * @details The adapter translates an application build request into process commands. It does
 * not start processes itself; the build engine owns execution, output and cancellation. This
 * keeps every adapter on one process/log/cancellation path.
 *
 * Implementations are plugins. The manager resolves one by buildSystemId() and
 * SuBuildSystem::Category.
 */
class SuBuildSystem
{
public:
    /// The category these adapters are registered under.
    static constexpr QLatin1String Category { "BuildSystem" };

    virtual ~SuBuildSystem() = default;

    /// Stable id, e.g. "cmake", "meson", "make".
    virtual QString buildSystemId() const = 0;

    /// Tools and adapter options this build system contributes. Core uses the descriptor both
    /// to render the plugin's preferences page and to resolve tools/options before a build.
    virtual SuBuildSystemDescriptor descriptor() const = 0;

    /**
     * @brief The configuration's default build directory, or empty for the core default.
     *
     * @details The core default is `<project>/build/<configuration-id>`. A source-tree build
     * system such as plain Make overrides this with the project directory so its default
     * configuration does not create an unused build directory in the source tree. A project or
     * workspace buildDirectory setting always wins over this default.
     */
    virtual QString defaultBuildDirectory(const QString& projectDirectory, const QString& configurationId) const
    {
        Q_UNUSED(projectDirectory);
        Q_UNUSED(configurationId);
        return {};
    }

    /**
     * @brief Whether the build service creates and validates the build directory before commands.
     *
     * @details Cargo returns false: the cargo tool creates its target directory itself and writes
     * CACHEDIR.TAG there, which `cargo clean` requires before it deletes a target directory. If
     * the service pre-created the directory, Cargo would treat it as foreign and Clean would
     * abort. An adapter returning false must ensure its own commands create the directory.
     */
    virtual bool serviceCreatesBuildDirectory() const
    {
        return true;
    }

    /**
     * @brief Adapter-specific request validation, after tools and toolchain are resolved.
     *
     * @details A false return rejects the request before a job is created, and @p error is
     * shown to the user. Adapters use this for options that depend on a tool the descriptor
     * cannot mark as required in every configuration (for example Make's optional Bear
     * compile-commands generation). The default accepts every request.
     */
    virtual bool validate(const SuBuildRequest& request, QString* error) const
    {
        Q_UNUSED(request);
        if (error)
        {
            error->clear();
        }
        return true;
    }

    virtual QList<SuBuildCommand> configureCommands(const SuBuildRequest& request) const = 0;
    virtual QList<SuBuildCommand> buildCommands(const SuBuildRequest& request) const = 0;
    virtual QList<SuBuildCommand> cleanCommands(const SuBuildRequest& request) const = 0;
    virtual QList<SuBuildCommand> installCommands(const SuBuildRequest& request) const = 0;

    /// Whether the configured build directory already contains a usable configuration.
    /// Clean uses this to avoid invoking a build tool on an unconfigured directory.
    virtual bool isConfigured(const SuBuildRequest& request) const
    {
        Q_UNUSED(request);
        return true;
    }

    /**
     * @brief Prepares @p request's build directory before the first build command runs.
     *
     * @details CMake uses this to write its File API query. The default does nothing. A false
     * return is reported as a build start failure, so an adapter should only fail for a real
     * I/O problem.
     */
    virtual bool prepareBuildDirectory(const SuBuildRequest& request, QString* error = nullptr)
    {
        Q_UNUSED(request);
        if (error)
        {
            error->clear();
        }
        return true;
    }

    /**
     * @brief Reports the files the adapter knows about for @p request's configuration.
     *
     * @details This is an optimization/metadata source, not the only discovery path: an empty
     * list means the build service falls back to its filesystem scanner. Implementations
     * should return only files that currently exist and should mark test executables through
     * testExecutables() rather than guessing from their names.
     */
    virtual QList<SuBuildArtifact> artifacts(const SuBuildRequest& request) const
    {
        Q_UNUSED(request);
        return {};
    }

    /**
     * @brief Whether an empty artifacts() answer is final.
     *
     * @details False by default: the build service then falls back to its filesystem scanner,
     * which is right for adapters that return symbols only when their metadata is available.
     * An adapter that always filters the scanner (Cargo removes build-script outputs) returns
     * true, so "no runnable targets" does not re-introduce the unfiltered scan.
     */
    virtual bool artifactsAreAuthoritative() const
    {
        return false;
    }

    /**
     * @brief Maps executable paths to the test names the build system registered.
     *
     * @details Keys are canonical or absolute paths. The build service applies the map to the
     * artifacts from either discovery path. An empty map means this build system has no test
     * metadata (or no tests), and every artifact stays isTest == false.
     */
    virtual QHash<QString, QStringList> testExecutables(const SuBuildRequest& request) const
    {
        Q_UNUSED(request);
        return {};
    }

    virtual QList<SuBuildTarget> targets(const SuBuildRequest& request) const
    {
        Q_UNUSED(request);
        return {};
    }

    /**
     * @brief Invalidates a cached build-system configuration when the request changed.
     * @param reason Set to a user-facing explanation when the adapter cleared something.
     * @return True when the configuration was invalidated and a fresh configure is required.
     * @details CMake uses this for a generator/compiler/toolchain-file change: an existing
     * CMakeCache.txt cannot switch those values, so the adapter removes the cache (and its
     * CMakeFiles) and the normal configure step regenerates it. The default does nothing.
     */
    virtual bool invalidateConfiguration(const SuBuildRequest& request, QString* reason = nullptr)
    {
        Q_UNUSED(request);
        if (reason)
        {
            reason->clear();
        }
        return false;
    }

    /**
     * @brief Creates the parser for this build system's diagnostics.
     * @return A parser owned by the caller, or nullptr to use the manager's generic parser.
     * @details The adapter knows the toolchain and therefore the output format. The manager
     * owns the parser for one job and deletes it through SuBuildDiagnosticParser.
     */
    virtual std::unique_ptr<SuBuildDiagnosticParser> createDiagnosticParser(const SuBuildRequest& request) const
    {
        Q_UNUSED(request);
        return {};
    }
};

QT_END_NAMESPACE

#define SuBuildSystem_iid "org.gusu.SuBuildSystem/1.0"

Q_DECLARE_INTERFACE(SuBuildSystem, SuBuildSystem_iid)
