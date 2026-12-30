// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuPythonRunConfiguration.h"

#include <QDialog>

QT_BEGIN_NAMESPACE

class SuProject;
class SuPythonRunConfigurationDialogPrivate;

/**
 * @class SuPythonRunConfigurationDialog
 * @brief Edits one saved Python run/debug configuration.
 *
 * @details The dialog owns no persistence: the caller stores the returned configuration through
 * SuPythonRunConfigurationStore. Script/module target, arguments, working directory,
 * environment and an interpreter override follow PyCharm's Python run-configuration form.
 */
class SuPythonRunConfigurationDialog : public QDialog
{
    Q_OBJECT

public:
    SuPythonRunConfigurationDialog(SuProject* project,
                                   const SuPythonRunConfiguration& configuration,
                                   QWidget* parent = nullptr);
    ~SuPythonRunConfigurationDialog() override;

    SuPythonRunConfiguration configuration() const;

protected:
    void accept() override;

private:
    SuPythonRunConfigurationDialogPrivate* impl;
};

QT_END_NAMESPACE
