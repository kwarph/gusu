// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuConsole.h"

#include <QList>

QT_BEGIN_NAMESPACE

class SuVcsService;

/**
 * @class SuVcsConsole
 * @brief The Git network-command console: the shared SuConsole plus VCS service wiring.
 *
 * @details Fetch, pull and push can take minutes on a slow network. Their processes are
 * registered in the Processes view and their raw output (Git progress lines included) is
 * forwarded here while they run, so the operation stays visible instead of disappearing until
 * a completion notification. The view owns no process and never runs Git itself.
 */
class GUSU_EXPORT SuVcsConsole : public SuConsole
{
    Q_OBJECT
public:
    explicit SuVcsConsole(QWidget* parent = nullptr);
    ~SuVcsConsole() override;

protected:
    void showEvent(QShowEvent* event) override;

private:
    void attachToVcsService();

    SuVcsService* mVcsService { nullptr };
    QList<QMetaObject::Connection> mConnections;
};

QT_END_NAMESPACE
