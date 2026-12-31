// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"
#include "SuService.h"
#include "SuBuildTypes.h"

#include <QObject>

QT_BEGIN_NAMESPACE

/**
 * @class SuBuildService
 * @brief The application-facing build service, provided by the build service plugin.
 *
 * @details The service is application/workspace scoped. Windows and views depend on this
 * interface instead of the concrete manager; profile-specific menus register their own
 * command handlers around it.
 */
class GUSU_EXPORT SuBuildService : public QObject, public SuService
{
    Q_OBJECT
public:
    explicit SuBuildService(QObject* parent = nullptr);

    QString serviceName() const override;

    virtual bool build(const SuBuildRequest& request, QString* error = nullptr) = 0;
    virtual void cancel(const QString& buildId) = 0;
    virtual SuBuildState stateForProject(const QString& projectName) const = 0;

    /// Builds the default request for a project's active configuration.
    virtual SuBuildRequest
    requestForProject(const QString& projectName, SuBuildAction action, QString* error = nullptr) const = 0;

    /**
     * @brief Builds the request for one explicit @p configurationId.
     * @details The empty id means the active configuration, exactly like the overload above.
     * The Run/Debug launch gates use the configuration recorded on the selected artifact, so
     * starting a Release binary rebuilds Release instead of whatever is currently active.
     */
    virtual SuBuildRequest requestForProject(const QString& projectName,
                                             const QString& configurationId,
                                             SuBuildAction action,
                                             QString* error = nullptr) const = 0;

    /**
     * @brief Enumerates the configurations the project can build, active one first.
     *
     * @details The list combines the active configuration, the debug/release defaults, the
     * configurations declared under `build/configuration/<id>/` in the project settings, and
     * existing configuration directories under `<project>/build/`. Ids are normalized and
     * de-duplicated. The executable catalog uses this to scan more than the active
     * configuration.
     */
    virtual QList<SuBuildConfiguration> configurationsForProject(const QString& projectName,
                                                                 QString* error = nullptr) const = 0;

    /// The last artifact snapshot for @p projectName; never scans.
    virtual QList<SuBuildArtifact> artifactsForProject(const QString& projectName) const = 0;

    /**
     * @brief A display preview of the build system's own build command for a configuration.
     *
     * @details The project's Build Steps page labels its System step with this command, the
     * way the reference IDE shows the Make step. Each entry is one command line (`program args`). The
     * default implementation returns nothing, so a consumer never has to special-case a build
     * service that does not implement it.
     */
    virtual QStringList buildCommandPreview(const QString& projectName,
                                            const QString& configurationId,
                                            SuBuildAction action,
                                            QString* error = nullptr) const;

    /**
     * @brief Rescans artifacts for @p projectName, or for every open project when it is empty.
     *
     * @details Discovery runs off the GUI thread; one artifactsChanged() per project is
     * emitted when the result is ready. A newer request for the same project supersedes an
     * older one. A failed scan keeps the previous snapshot and emits artifactRefreshFailed().
     */
    virtual void refreshArtifacts(const QString& projectName = {}) = 0;

signals:
    void stateChanged(const QString& projectName, const QString& buildId, SuBuildState state);
    void output(const SuBuildOutput& output);
    void diagnostic(const SuBuildDiagnostic& diagnostic);
    void progress(const SuBuildProgress& progress);
    void finished(const SuBuildResult& result);

    /// A complete artifact snapshot for one project, including non-executable artifacts.
    void artifactsChanged(const QString& projectName, const QList<SuBuildArtifact>& artifacts);

    /// A scan could not produce a snapshot; consumers keep showing the previous one.
    void artifactRefreshFailed(const QString& projectName, const QString& message);

    /**
     * @brief A build request was rejected before a build job started.
     *
     * @details This is the preflight path: no project build-system adapter, a missing or
     * non-executable build tool, an invalid toolchain, an unwritable build directory, or
     * project buffers that could not be saved. Nothing was queued, so no stateChanged() or
     * finished() follows. build() still returns @c false and fills its @c error argument; the
     * signal exists so the Build console can show the reason instead of leaving the last
     * output in place. @p message is the same display text.
     */
    void errorOccurred(const QString& projectName, const QString& message);
};

QT_END_NAMESPACE
