// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuProjectCreator.h"

#include <QcwPluginTemplate.h>

QT_BEGIN_NAMESPACE

class SuPythonProjectCreator : public SuProjectCreator
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID "org.gusu.SuProjectCreator" FILE "gspythonproject.json")
    Q_INTERFACES(SuProjectCreator)
    QCW_PLUGIN_INTERFACE

public:
    QString projectCategory() const override;
    QString typeDisplayText() const override;
    QString buildSystemId() const override;
    QString toolchainProviderId() const override;
    SuProjectCreatingPanel* createCreatingPanel() override;

    bool validate(const QString& name, const QString& location, QString* error = nullptr) const override;

protected:
    bool hasExistingProject(const QString& location) const override;
    bool validateAddition(const QString& name, const QString& location, QString* error = nullptr) const override;
    bool validateExisting(const SuProjectContext& context, QString* error = nullptr) const override;
    bool postCreate(SuProject* project, QString* error = nullptr) override;
    void cleanupAfterFailedCreate(SuProject* project) override;

private:
    QStringList mCreatedFiles;
    QString mCreatedDirectory;
};

QT_END_NAMESPACE
