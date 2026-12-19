// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <QcwPluginTemplate.h>
#include <QcwViewCreator.h>

QT_BEGIN_NAMESPACE

/**
 * @class SuVcsDiffViewCreator
 * @brief Creates SuVcsDiffView instances from their saved comparing target.
 *
 * @details The creator is deliberately thin: the view type is stable, one view exists per
 * compared file, and the arguments that describe the target (repository root, both absolute
 * paths and both revisions) are the same ones saved with the tab, so a restored session asks
 * the VCS service for the current content again instead of restoring stale text.
 */
class SuVcsDiffViewCreator : public QcwViewCreator
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID "org.qcw.QcwViewCreator" FILE "gsvcsdiffview.json")
    Q_INTERFACES(QcwViewCreator)
    QCW_PLUGIN_INTERFACE

public:
    QString defaultWindowTitle() const override;
    QIcon defaultViewIcon() const override;
    bool singleInstancePerWindow() const override;

protected:
    QcwView* doCreate(QWidget* parent, const QList<QVariant>& args) override;
};

QT_END_NAMESPACE
