// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <QcwPluginTemplate.h>
#include <QcwViewCreator.h>

#include <QStringList>

QT_BEGIN_NAMESPACE

class SuBuildService;
class SuExecutablesModel;

class SuExecutablesViewCreator : public QcwViewCreator
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID "org.qcw.QcwViewCreator" FILE "gsexecutablesview.json")
    Q_INTERFACES(QcwViewCreator)
    QCW_PLUGIN_INTERFACE

public:
    QString defaultWindowTitle() const override;
    QIcon defaultViewIcon() const override;

    bool singleInstancePerWindow() const override
    {
        return true;
    }

protected:
    QcwView* doCreate(QWidget* parent, const QList<QVariant>& args) override;

private:
    void attachBuildService();
    void refreshProjects();
    QStringList openProjectNames() const;

    SuExecutablesModel* mModel { nullptr };
    SuBuildService* mBuildService { nullptr };
};
