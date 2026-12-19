// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuSyntaxHighlightProvider.h"

#include <QcwPluginTemplate.h>
#include <QcwViewCreator.h>

QT_BEGIN_NAMESPACE

/**
 * @class SuCppEditorCreator
 * @brief Creates `gusu.SuCppEditor` views and lends their syntax highlighter to snapshots.
 *
 * @details Besides the view factory, the creator implements SuSyntaxHighlightProvider so the
 * diff view can colour a C/C++ snapshot without an editor instance. The engine choice matches
 * SuCppEditor (tree-sitter when the session accepts the text, the lexical fallback otherwise);
 * only the roles leave this class, so the consumer owns theme and mapping.
 */
class SuCppEditorCreator : public QcwViewCreator, public SuSyntaxHighlightProvider
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID "org.qcw.QcwViewCreator" FILE "gscppeditor.json")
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
