// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <QDialog>
#include <QString>

QT_BEGIN_NAMESPACE

class SuProject;
class SuRunConfigurationDialogPrivate;

/**
 * @class SuRunConfigurationDialog
 * @brief Edits the arguments, working directory and environment Run and Debug share.
 *
 * @details The values are stored per target in the project INI (see SuLaunchConfiguration),
 * so configuring the target once changes both the Run action and the Debug dialog's defaults.
 * Only the three launch fields live here; debugger switches stay in the debug dialog.
 */
class SuRunConfigurationDialog : public QDialog
{
    Q_OBJECT
public:
    SuRunConfigurationDialog(SuProject* project, const QString& targetName, QWidget* parent = nullptr);
    ~SuRunConfigurationDialog() override;

protected:
    void accept() override;

private:
    SuRunConfigurationDialogPrivate* impl;
};

QT_END_NAMESPACE
