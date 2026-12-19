// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuRunService.h"

QT_BEGIN_NAMESPACE

class SuRunServiceImplPrivate;

/**
 * @class SuRunServiceImpl
 * @brief The process engine behind SuRunService.
 *
 * @details One QProcess per run id; jobs run concurrently. Termination is timer-based and never
 * blocks the GUI thread. The class also ensures the origin window's Run console host exists and
 * reveals it before announcing a new run; it stores no window or view pointer.
 */
class SuRunServiceImpl : public SuRunService
{
    Q_OBJECT
public:
    explicit SuRunServiceImpl(QObject* parent = nullptr);
    ~SuRunServiceImpl() override;

    void stop() override;

    QString start(const SuRunRequest& request, QWidget* origin, QString* error = nullptr) override;
    void terminate(const QString& runId) override;
    void terminateForWindow(QWidget* origin) override;
    bool isRunning(const QString& runId) const override;
    int activeRunCountForWindow(QWidget* origin) const override;
    bool writeInput(const QString& runId, const QByteArray& data, QString* error = nullptr) override;

private:
    SuRunServiceImplPrivate* impl;
};

QT_END_NAMESPACE
