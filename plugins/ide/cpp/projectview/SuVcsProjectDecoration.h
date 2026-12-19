// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuVcsTypes.h"

#include <QObject>
#include <QSet>
#include <QString>

QT_BEGIN_NAMESPACE

class SuProjectModel;
class SuVcsService;

/**
 * @class SuVcsProjectDecoration
 * @brief Translates SuVcsService snapshots into SuProjectModel status decorations.
 *
 * @details The adapter owns no state beyond the set of repository roots it has applied: the
 * model owns the rows, the service owns the snapshots. It subscribes to status/removal/set
 * changes, rebuilds a per-repository absolute-path map, and calls
 * SuProjectModel::setVcsStatuses(). A directory change reported by the model becomes a
 * requestRefresh() on the service; the project layer itself stays unaware of VCS.
 *
 * The adapter is created once by the project view creator, with the process-wide
 * SuProjectModel. A null service resolves SuServices::get<SuVcsService>() and, when VCS is not
 * installed, the adapter is inert.
 */
class SuVcsProjectDecoration : public QObject
{
    Q_OBJECT
public:
    explicit SuVcsProjectDecoration(SuProjectModel* model, SuVcsService* service = nullptr, QObject* parent = nullptr);
    ~SuVcsProjectDecoration() override;

private:
    void applyStatus(const SuVcsRepositoryStatus& status);
    void applySnapshot();
    void clearRepository(const QString& root);

    SuProjectModel* mModel { nullptr };
    SuVcsService* mService { nullptr };
    QSet<QString> mAppliedRoots;
};

QT_END_NAMESPACE
