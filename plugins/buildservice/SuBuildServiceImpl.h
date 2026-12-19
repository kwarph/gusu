// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuBuildService.h"

QT_BEGIN_NAMESPACE

class SuBuildServiceImplPrivate;

/**
 * @class SuBuildServiceImpl
 * @brief Application/workspace-scoped build engine.
 *
 * @details The build service plugin constructs it and registers it in SuServices. It resolves a
 * project's build-system adapter, runs configure/build/clean commands through one process
 * runner, and broadcasts state, output, diagnostics and the final result. It has no UI
 * dependencies.
 */
class SuBuildServiceImpl : public SuBuildService
{
    Q_OBJECT
public:
    explicit SuBuildServiceImpl(QObject* parent = nullptr);
    ~SuBuildServiceImpl() override;

    void stop() override;

    bool build(const SuBuildRequest& request, QString* error = nullptr) override;
    void cancel(const QString& buildId) override;
    SuBuildState stateForProject(const QString& projectName) const override;

    /// Builds the default request for a project's active configuration. The manager fills
    /// missing values from project settings and the project creator's build-system id.
    SuBuildRequest
    requestForProject(const QString& projectName, SuBuildAction action, QString* error = nullptr) const override;
    SuBuildRequest requestForProject(const QString& projectName,
                                     const QString& configurationId,
                                     SuBuildAction action,
                                     QString* error = nullptr) const override;

    QList<SuBuildConfiguration> configurationsForProject(const QString& projectName,
                                                         QString* error = nullptr) const override;

    QStringList buildCommandPreview(const QString& projectName,
                                    const QString& configurationId,
                                    SuBuildAction action,
                                    QString* error = nullptr) const override;
    QList<SuBuildArtifact> artifactsForProject(const QString& projectName) const override;
    void refreshArtifacts(const QString& projectName = {}) override;

private:
    /// The active configuration id, normalized, with the debug fallback.
    QString activeConfigurationId(const QString& projectName) const;

    /// Resolves a request for one explicit configuration id.
    SuBuildRequest resolveRequest(const QString& projectName,
                                  const QString& configurationId,
                                  SuBuildAction action,
                                  QString* error = nullptr) const;

    /// All candidate configuration ids for a project, active first and de-duplicated.
    QStringList configurationIds(const QString& projectName) const;

    SuBuildServiceImplPrivate* impl;
};

QT_END_NAMESPACE
