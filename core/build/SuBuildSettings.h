// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuBuildDescriptors.h"
#include "SuGlobal.h"

#include <QLatin1String>
#include <QString>
#include <QStringList>
#include <QVariant>
#include <QVariantMap>

QT_BEGIN_NAMESPACE

class SuProject;

/**
 * @struct SuBuildSettings
 * @brief Generic build/run defaults and the setting-key resolver.
 *
 * @details Generic fields resolve as `build/configuration/<id>/<name>` -> `build/<name>` ->
 * `gusu/build/<name>` -> default. Plugin-contributed options resolve as
 * `<prefix>/<key>` -> `gusu/<prefix>/<key>` -> descriptor default, where the prefix is
 * `build/<buildSystemId>` or `toolchain/<providerId>`. Executables resolve from
 * `tools/<toolId>` -> `gusu/tools/<toolId>`. Core never interprets a plugin key; it only
 * resolves the scope.
 */
struct GUSU_EXPORT SuBuildSettings
{
    static constexpr QLatin1String SaveBeforeBuildKey { "gusu/build/saveBeforeBuild" };
    static constexpr QLatin1String BuildBeforeRunKey { "gusu/build/buildBeforeRun" };

    /// 0 means "let the native build tool choose"; adapters omit --parallel/-j then.
    static int defaultParallelJobs();
    static QStringList defaultBuildArguments();
    static bool defaultSaveBeforeBuild();
    static bool defaultBuildBeforeRun();

    /**
     * @brief The effective value for a generic field.
     * @param project The project, or nullptr to read only the workspace default.
     * @param configurationId The normalized configuration id, or empty for a project-level key.
     * @param name The short key, for example `parallelJobs`.
     */
    static QVariant
    value(const SuProject* project, const QString& configurationId, const QString& name, const QVariant& fallback);

    /// Generic project/workspace scoped value (tools and plugin options).
    static QVariant scopedValue(const SuProject* project,
                                const QString& projectKey,
                                const QString& workspaceKey,
                                const QVariant& fallback);

    /// The explicitly configured executable for @p id, or empty (fall back to discovery).
    static QString toolPath(const SuProject* project, const QString& id);

    /// One plugin option; @p prefix is `build/<systemId>` or `toolchain/<providerId>`.
    static QVariant
    option(const SuProject* project, const QString& prefix, const QString& key, const QVariant& fallback);

    /// Resolves every declared option with its descriptor default as fallback.
    static QVariantMap
    options(const SuProject* project, const QString& prefix, const QList<SuBuildSettingField>& fields);

    static bool saveBeforeBuild(const SuProject* project);
    static bool buildBeforeRun(const SuProject* project);
    static bool buildBeforeRun(const QString& projectName);
};

QT_END_NAMESPACE
