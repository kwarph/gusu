// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"

#include <QObject>
#include <QPointer>
#include <QString>

#include <functional>

QT_BEGIN_NAMESPACE

class SuBuildService;

/**
 * @class SuBuildGate
 * @brief Runs "build the owning project, then launch" for the Run and Debug entry points.
 *
 * @details Build and Run stay independent services: this helper only sequences them. A launch
 * command asks the gate to build the project first and receives one completion callback after
 * that build finishes, so the executable the user selected is never older than the sources.
 * The gate never starts the process itself.
 *
 * One request is pending at a time. A second call replaces the first completion (the user
 * clicked Run/Debug again), and @c cancel() drops it without a callback. When the project is
 * already building, the gate waits for that job instead of starting a duplicate; otherwise it
 * starts a fresh build even when the project was built before.
 */
class GUSU_EXPORT SuBuildGate : public QObject
{
    Q_OBJECT
public:
    /// @p success is true only for a completed, successful build; @p message is the build
    /// result message or a local validation error.
    using Completion = std::function<void(bool success, const QString& message)>;

    explicit SuBuildGate(QObject* parent = nullptr);
    ~SuBuildGate() override;

    /// The build service to use. Null makes every request complete with an error.
    void setBuildService(SuBuildService* service);
    SuBuildService* buildService() const;

    /**
     * @brief Builds @p projectName (in @p configurationId, empty for the active one) and calls
     *        @p done once.
     * @return False when the request could not even start; @p done is still called.
     */
    bool buildBeforeLaunch(const QString& projectName, const QString& configurationId, Completion done);

    /// Drops the pending completion without calling it.
    void cancel();

private:
    void finish(bool success, const QString& message);
    void disconnectResult();

private:
    QPointer<SuBuildService> mService;
    QMetaObject::Connection mFinishedConnection;
    QString mProjectName;
    QString mBuildId;
    Completion mDone;
};

QT_END_NAMESPACE
