// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuSyntaxHighlightProvider.h"

#include <QcwPluginTemplate.h>
#include <QcwViewCreator.h>

QT_BEGIN_NAMESPACE

/**
 * @class SuPythonEditorCreator
 * @brief Creates `gusu.SuPythonEditor` views and lends the Python highlighter to snapshots.
 *
 * @details The creator registers the `python` file type for the `rs` suffix, associates it with
 * `gusu.SuPythonEditor`, and implements SuSyntaxHighlightProvider so diff and History views
 * colour a Python snapshot without an editor instance. There is no content probe: Python sources
 * are identified by suffix.
 */
class SuPythonEditorCreator : public QcwViewCreator, public SuSyntaxHighlightProvider
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID "org.qcw.QcwViewCreator" FILE "gspythoneditor.json")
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
    bool restoreLazily(const QList<QVariant>& args) const override;
    void doRegisterContributions() override;
};

QT_END_NAMESPACE
