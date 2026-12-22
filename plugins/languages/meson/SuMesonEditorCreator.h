// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuSyntaxHighlightProvider.h"

#include <QcwPluginTemplate.h>
#include <QcwViewCreator.h>

QT_BEGIN_NAMESPACE

/**
 * @class SuMesonEditorCreator
 * @brief Creates `gusu.SuMesonEditor` views and lends the Meson highlighter to snapshots.
 *
 * @details The creator claims the exact Meson project file names (`meson.build`,
 * `meson.options`, legacy `meson_options.txt`) and implements SuSyntaxHighlightProvider so diff
 * and History views color a Meson snapshot without an editor instance.
 */
class SuMesonEditorCreator : public QcwViewCreator, public SuSyntaxHighlightProvider
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID "org.qcw.QcwViewCreator" FILE "gsmesoneditor.json")
    Q_INTERFACES(QcwViewCreator SuSyntaxHighlightProvider)
    QCW_PLUGIN_INTERFACE

public:
    QString defaultWindowTitle() const override;
    QIcon defaultViewIcon() const override;

    // --- SuSyntaxHighlightProvider --------------------------------------------------------
    bool supportsPath(const QString& path) const override;
    SuTextHighlightSpans highlight(const QString& path, const QString& text) const override;

protected:
    QcwView* doCreate(QWidget* parent, const QList<QVariant>& args) override;
    void doRegisterContributions() override;
};

QT_END_NAMESPACE
