// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuDebugTypes.h"
#include "SuGlobal.h"

#include <QDialog>

QT_BEGIN_NAMESPACE

class SuDebugLaunchDialogPrivate;

/**
 * @class SuDebugLaunchDialog
 * @brief One local launch configuration: program, arguments, cwd, environment, stop-at-entry.
 *
 * @details The dialog lives in core because two views open it: the Executables view (the regular
 * entry point, which can also prefill one artifact) and, through lastRequest(), the Debug view's
 * Relaunch. The last accepted configuration is persisted in QcwSettings (`gusu/debug/launch`)
 * with the helpers below, so a debug session never has to retype it. Attach does not use this
 * dialog (it asks for a pid).
 */
class GUSU_EXPORT SuDebugLaunchDialog : public QDialog
{
    Q_OBJECT
public:
    explicit SuDebugLaunchDialog(QWidget* parent = nullptr);
    ~SuDebugLaunchDialog() override;

    /// The launch request built from the fields; valid after accept().
    SuDebugLaunchRequest request() const;
    void setRequest(const SuDebugLaunchRequest& request);

    /// The persisted configuration, or a launch request with stopAtMain when none was saved.
    static SuDebugLaunchRequest lastRequest();
    /// Replaces the persisted configuration.
    static void saveRequest(const SuDebugLaunchRequest& request);

protected:
    void accept() override;

private:
    SuDebugLaunchDialogPrivate* impl;
    friend class SuDebugLaunchDialogPrivate;
};

QT_END_NAMESPACE
