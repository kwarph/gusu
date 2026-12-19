// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <QcwPluginTemplate.h>
#include <QcwViewCreator.h>

QT_BEGIN_NAMESPACE

/**
 * @brief The gsdiffview plugin: the generic diff view creator and the SuDiffService provider.
 *
 * @details One plugin owns both sides of the feature because they always ship together: the
 * creator makes the view for session restore and for the service, and doRegisterContributions()
 * registers the service the window command uses.
 */
class SuDiffViewCreator : public QcwViewCreator
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID "org.qcw.QcwViewCreator" FILE "gsdiffview.json")
    Q_INTERFACES(QcwViewCreator)
    QCW_PLUGIN_INTERFACE

public:
    QString defaultWindowTitle() const override;
    QIcon defaultViewIcon() const override;
    bool singleInstancePerWindow() const override;

protected:
    QcwView* doCreate(QWidget* parent, const QList<QVariant>& args) override;
    void doRegisterContributions() override;
};

QT_END_NAMESPACE
