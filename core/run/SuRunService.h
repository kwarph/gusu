// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"
#include "SuService.h"
#include "SuRunTypes.h"

#include <QByteArray>
#include <QObject>

QT_BEGIN_NAMESPACE

class QWidget;

/**
 * @class SuRunService
 * @brief Application/workspace-scoped process lifecycle for user programs.
 *
 * @details The service owns one QProcess per run id and broadcasts run-id-scoped state,
 * output and results. It knows no console page and stores no window pointer. `origin` only
 * selects the window id carried by SuRunInfo so a per-window Run console can filter events.
 *
 * The service is a contract in core; `SuRunServiceImpl` in the run service plugin is the
 * implementation. All methods and signals run on the GUI thread.
 */
class GUSU_EXPORT SuRunService : public QObject, public SuService
{
    Q_OBJECT
public:
    explicit SuRunService(QObject* parent = nullptr);

    QString serviceName() const override;

    /**
     * @brief Starts @p request and returns its run id.
     * @param origin The widget that asked; its window id is stamped on the run. May be null.
     * @param error Receives a synchronous validation failure. On failure the returned id is
     *              empty and no process or job is left behind.
     */
    virtual QString start(const SuRunRequest& request, QWidget* origin, QString* error = nullptr) = 0;

    /// Requests termination of one run. Unknown or finished ids are ignored.
    virtual void terminate(const QString& runId) = 0;

    /// Requests termination of every active run started from @p origin's window.
    virtual void terminateForWindow(QWidget* origin) = 0;

    /// Writes @p data to a running run's stdin. Returns false when the run is unknown,
    /// finished, or its input pipe is closed; @p error receives the reason.
    virtual bool writeInput(const QString& runId, const QByteArray& data, QString* error = nullptr) = 0;

    virtual bool isRunning(const QString& runId) const = 0;

    /// Number of active runs started from @p origin's window; 0 when no window is found.
    virtual int activeRunCountForWindow(QWidget* origin) const = 0;

signals:
    void started(const SuRunInfo& info);
    void stateChanged(const QString& runId, SuRunState state);
    void output(const SuRunOutput& output);
    void finished(const SuRunResult& result);
};

QT_END_NAMESPACE
