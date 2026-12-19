// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuClangdSettings.h"
#include "SuLspSessionService.h"

#include <QJsonValue>
#include <QString>
#include <QStringList>

QT_BEGIN_NAMESPACE

/**
 * @class SuClangdService
 * @brief The clangd policy on top of SuLspSessionService.
 *
 * @details Supplies the executable and arguments, the project-bounded compile-database
 * discovery, the C/C++ languageId, the header/source companion that references/rename
 * pre-warm, and the translation of clangd's own command-shaped code actions. Sessions,
 * document synchronization, request dispatch, diagnostics gating, crash restart and shutdown
 * are inherited.
 */
class SuClangdService : public SuLspSessionService
{
    Q_OBJECT
public:
    explicit SuClangdService(QObject* parent = nullptr);
    ~SuClangdService() override = default;

protected:
    QString serverId() const override;
    QString serverExecutable() const override;
    bool prepare(QString* error = nullptr) override;
    QStringList serverArguments(const SuLspRoot& root) const override;
    bool discoverRoot(const QString& path,
                      const QString& contextPath,
                      const QList<SuLspProject>& projects,
                      SuLspRoot* root) const override;
    QString languageIdForPath(const QString& path) const override;
    QString queryCompanion(const QString& path) const override;
    bool refreshesClosedFilesOnDisk() const override;
    QList<SuCodeAction> convertCodeActions(const QJsonValue& value) const override;

private:
    SuClangdSettings mSettings;
};

QT_END_NAMESPACE
