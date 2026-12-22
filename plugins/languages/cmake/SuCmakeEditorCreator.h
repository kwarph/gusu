// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuSyntaxHighlightProvider.h"

#include <QcwPluginTemplate.h>
#include <QcwViewCreator.h>

QT_BEGIN_NAMESPACE

/**
 * @class SuCmakeEditorCreator
 * @brief Creates `gusu.SuCmakeEditor` views and lends the CMake highlighter to snapshots.
 *
 * @details The creator claims `CMakeLists.txt` by exact file name and `*.cmake` plus
 * `*.cmake.in` by suffix, and implements SuSyntaxHighlightProvider so the diff and History
 * views color a CMake snapshot without an editor instance. It also registers the project
 * build-file synchronizer (docs/project-cmake-sync-design.md).
 */
class SuCmakeEditorCreator : public QcwViewCreator, public SuSyntaxHighlightProvider
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID "org.qcw.QcwViewCreator" FILE "gscmakeeditor.json")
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
