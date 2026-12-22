// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuEditorTheme.h"
#include "SuTextEditor.h"

#include <QHash>
#include <QString>

QT_BEGIN_NAMESPACE

class QAction;
class QcwCommandHandler;
class QMenu;
class SuHighlighter;
class SuLspEditorSupport;
class SuOutlineProxyModel;
class SuViewportHighlighter;

/**
 * @class SuSqlEditor
 * @brief The SQL editor: shared text editing plus tree-sitter syntax/folds and project-local
 *        language intelligence.
 *
 * @details The editor attaches the SQL syntax session (highlighting, folds and snapshot
 * highlighting) and translates the language-neutral lifecycle hooks into SuLspEditorSupport
 * calls for the built-in SQL language service. The service stays outside the editor, so a .sql
 * file still opens, edits and saves when its provider plugin is absent.
 */
class SuSqlEditor : public SuTextEditor
{
    Q_OBJECT
public:
    explicit SuSqlEditor(QWidget* parent = nullptr);
    ~SuSqlEditor() override;

    QHash<QString, QcwCommandHandler*> commandHandlers() const override;

protected:
    void documentOpened(const QString& path) override;
    void documentSnapshotOpened(const QString& path) override;
    void toggleLineComment() override
    {
        toggleSelectedLines(QStringLiteral("--"));
    }
    void toggleEndOfLineComment() override
    {
        toggleSelectedLineEnds(QStringLiteral("--"));
    }
    SuTextEditor::StringLineBreakMode stringLineBreakMode() const override
    {
        return SuTextEditor::StringLineBreakMode::None;
    }
    SuOutlineProxyModel* createOutlineModel() override;
    void populateContextMenu(QMenu* menu) override;
    void changeEvent(QEvent* event) override;
    void showEvent(QShowEvent* event) override;
    void retranslateUi() override;

private:
    void installSyntaxForDocument();
    void installHighlighter();
    void reloadTheme();
    void applyThemeToHighlighter();

    SuLspEditorSupport* mSupport { nullptr };
    SuHighlighter* mHighlighter { nullptr };
    SuViewportHighlighter* mViewportHighlighter { nullptr };
    SuEditorTheme mTheme;
    bool mThemeDirty { false };
    QcwCommandHandler* mDefinitionHandler { nullptr };
    QcwCommandHandler* mCompletionHandler { nullptr };
    QAction* mDefinitionAction { nullptr };
    QAction* mCompletionAction { nullptr };
};

QT_END_NAMESPACE
