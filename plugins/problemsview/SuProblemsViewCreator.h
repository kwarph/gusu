// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <QcwPluginTemplate.h>
#include <QcwViewCreator.h>

QT_BEGIN_NAMESPACE

class SuProblemsModel;

class SuProblemsViewCreator : public QcwViewCreator
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID "org.qcw.QcwViewCreator" FILE "gsproblemsview.json")
    Q_INTERFACES(QcwViewCreator)
    QCW_PLUGIN_INTERFACE

public:
    QString defaultWindowTitle() const override;
    QIcon defaultViewIcon() const override;
    bool singleInstancePerWindow() const override;

protected:
    QcwView* doCreate(QWidget* parent, const QList<QVariant>& args) override;

private:
    void ensureModel();

    SuProblemsModel* mModel { nullptr };
    bool mSubscribed { false };
    quint64 mRevision { 0 };
};

QT_END_NAMESPACE
