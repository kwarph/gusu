// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuConsole.h"

#include <QList>

QT_BEGIN_NAMESPACE

class SuBuildService;

/**
 * @class SuBuildConsole
 * @brief The build-output console: the shared SuConsole plus the build service wiring.
 *
 * @details The view is a generic consumer: it finds the application build service through the
 * service host and never starts or owns a build process itself. It only decides what a build
 * does to the console — a new build clears it, output is appended and the result is announced —
 * while the text surface, the find bar and the output policy live in SuConsole.
 */
class GUSU_EXPORT SuBuildConsole : public SuConsole
{
    Q_OBJECT
public:
    explicit SuBuildConsole(QWidget* parent = nullptr);
    ~SuBuildConsole() override;

protected:
    void showEvent(QShowEvent* event) override;

private:
    void attachToBuildService();

    /// Enables Stop and mirrors the Run console: a red Stop icon while the build runs, the
    /// palette-tinted one otherwise.
    void setBuildStopState(bool running);

    SuBuildService* mBuildService { nullptr };
    QString mActiveBuildId;
    QList<QMetaObject::Connection> mConnections;
};

QT_END_NAMESPACE
