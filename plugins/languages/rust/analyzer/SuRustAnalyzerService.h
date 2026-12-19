// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuLspSessionService.h"
#include "SuRustAnalyzerSettings.h"

#include <QJsonObject>
#include <QJsonValue>
#include <QList>
#include <QProcessEnvironment>
#include <QString>
#include <QStringList>

QT_BEGIN_NAMESPACE

/**
 * @class SuRustAnalyzerService
 * @brief The rust-analyzer policy on top of SuLspSessionService.
 *
 * @details Supplies the executable, the project's Cargo toolchain environment, the Cargo
 * workspace root, the `rust` languageId and the rust-analyzer initialization options; it also
 * accepts diagnostics for workspace files the editor never opened. Sessions, synchronization,
 * request dispatch, diagnostics gating, crash restart and shutdown are inherited.
 */
class SuRustAnalyzerService : public SuLspSessionService
{
    Q_OBJECT
public:
    explicit SuRustAnalyzerService(QObject* parent = nullptr);
    ~SuRustAnalyzerService() override = default;

protected:
    QString serverId() const override;
    QString serverExecutable() const override;
    bool prepare(QString* error = nullptr) override;
    QStringList serverArguments(const SuLspRoot& root) const override;
    QProcessEnvironment serverEnvironment(const SuLspRoot& root) const override;
    bool discoverRoot(const QString& path,
                      const QString& contextPath,
                      const QList<SuLspProject>& projects,
                      SuLspRoot* root) const override;
    QString languageIdForPath(const QString& path) const override;
    void extendInitializeParams(QJsonObject& params, const SuLspRoot& root) const override;
    bool acceptsDiagnosticsForClosedPath(const QString& path, const SuLspRoot& root) const override;
    bool handleServerRequestExtra(const QString& method, const QJsonObject& params, QJsonValue* result) override;
    bool handleNotificationExtra(const QString& method, const QJsonObject& params, QString* status) override;

private:
    SuRustAnalyzerSettings mSettings;
};

QT_END_NAMESPACE
