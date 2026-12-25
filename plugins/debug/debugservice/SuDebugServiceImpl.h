// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuDebugService.h"
#include "SuService.h"

#include <QPointer>
#include <QSet>

QT_BEGIN_NAMESPACE

class SuBuildGate;
class SuDapClient;
class SuBreakpointManager;
class SuDebugSession;

/// Starts the configured DAP adapter, applies the workspace breakpoints and forwards events.
class SuDebugServiceImpl : public SuDebugService, public SuService
{
    Q_OBJECT
public:
    explicit SuDebugServiceImpl(QObject* parent = nullptr);
    ~SuDebugServiceImpl() override;

    QString serviceName() const override;

    SuBreakpointManager* breakpoints() const override;
    SuDebugSession* session() const override;
    bool startSession(QWidget* origin, const SuDebugLaunchRequest& request) override;
    void stopSession() override;
    bool isActive() const override;

    QString originWindowId() const override;
    SuDebugLaunchRequest lastRequest() const override;
    bool relaunch(QWidget* origin) override;

private:
    void applyBreakpoints(bool configureAfter);
    void onBreakpointRequestFinished(bool success, const QString& message);
    void finishConfiguration();
    void reportError(const QString& message);
    void startPendingRelaunch();
    /// Builds the owning project, then continues with the relaunch. Used by relaunch() only.
    bool startRelaunch(QWidget* origin);
    QString outputCategory(const QString& category, const QString& text) const;

private:
    SuBreakpointManager* mBreakpoints { nullptr };
    QPointer<SuDapClient> mClient;
    QPointer<SuDebugSession> mSession;
    QPointer<QWidget> mOrigin;
    QPointer<QWidget> mRelaunchOrigin;
    SuDebugLaunchRequest mLastRequest;
    QString mOriginWindowId;
    QSet<QString> mSentBreakpointPaths;
    int mPendingBreakpointRequests { 0 };
    bool mConfigureAfterBreakpoints { false };
    bool mLaunchAfterBreakpoints { false };
    bool mStopAtMain { false };
    bool mApplying { false };
    bool mDirty { false };
    bool mRelaunchPending { false };
    bool mSessionRunning { false };
    bool mInferiorStarted { false };
    SuBuildGate* mLaunchGate { nullptr };
};

QT_END_NAMESPACE
