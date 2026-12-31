// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuEditorTheme.h"
#include "SuTextEditor.h"

#include <QHash>
#include <QString>

QT_BEGIN_NAMESPACE

class QAction;
class QMenu;
class QProcess;
class QToolBar;
class QcwCommandHandler;
class SuHighlighter;
class SuLspEditorSupport;
class SuOutlineProxyModel;
class SuViewportHighlighter;

/**
 * @class SuPythonEditor
 * @brief The Python editor view: the shared text editor plus tree-sitter and the language service.
 *
 * @details The editor installs the Python syntax session (highlighting, folds and the syntax-tree
 * Outline) and translates the language-neutral lifecycle hooks into SuLspEditorSupport calls.
 * The language service stays outside SuTextEditor, so a .py file still opens, edits and saves
 * when no Python provider is installed.
 *
 * There is no header/source counterpart. A document above the language cap, or a missing/
 * unavailable grammar or query, falls back to the lexical SuPythonHighlighter.
 */
class SuPythonEditor : public SuTextEditor
{
    Q_OBJECT
public:
    explicit SuPythonEditor(QWidget* parent = nullptr);
    ~SuPythonEditor() override;

    QHash<QString, QcwCommandHandler*> commandHandlers() const override;

    /// The Run/Debug Current File toolbar shown at the top right of an editor tab.
    QToolBar* topRightToolBar() const override;

    /**
     * @brief Sets the document whose language context this editor inherits.
     * @details The editor service passes the navigation source as the creator's second
     * argument. It must be set before openPath()/documentOpened(), because that is when the
     * language support opens the document.
     */
    void setLanguageContextPath(const QString& path);

    /// Runs or debugs the editor's file through the project's selected interpreter.
    bool runCurrentFile(bool debug = false);

protected:
    void documentOpened(const QString& path) override;
    void documentSnapshotOpened(const QString& path) override;
    SuTextEditor::StringLineBreakMode stringLineBreakMode() const override
    {
        return SuTextEditor::StringLineBreakMode::None;
    }
    QString stringLineBreakInsertion(const QString& text, int position) const override;
    SuOutlineProxyModel* createOutlineModel() override;
    void populateContextMenu(QMenu* menu) override;
    void changeEvent(QEvent* event) override;
    void showEvent(QShowEvent* event) override;
    void retranslateUi() override;

private:
    void installHighlighter();
    void installSyntaxForDocument();
    void reloadTheme();
    void requestTypeHierarchy();
    void formatDocumentWithFormatter();

    SuLspEditorSupport* mSupport { nullptr };
    SuHighlighter* mHighlighter { nullptr };
    SuViewportHighlighter* mViewportHighlighter { nullptr };
    QString mLanguageContextPath;
    SuEditorTheme mTheme;
    bool mThemeDirty { false };
    QcwCommandHandler* mDefinitionHandler { nullptr };
    QcwCommandHandler* mCompletionHandler { nullptr };
    QcwCommandHandler* mReferencesHandler { nullptr };
    QcwCommandHandler* mTypeHierarchyHandler { nullptr };
    QcwCommandHandler* mRenameHandler { nullptr };
    QcwCommandHandler* mCodeActionsHandler { nullptr };
    QcwCommandHandler* mFormatHandler { nullptr };
    QAction* mDefinitionAction { nullptr };
    QAction* mReferencesAction { nullptr };
    QAction* mTypeHierarchyAction { nullptr };
    QAction* mCompletionAction { nullptr };
    QAction* mRenameAction { nullptr };
    QAction* mCodeActionsAction { nullptr };
    QAction* mFormatAction { nullptr };
    QAction* mRunAction { nullptr };
    QAction* mDebugAction { nullptr };
    QToolBar* mRunToolBar { nullptr };
    QProcess* mFormatProcess { nullptr };
};

QT_END_NAMESPACE
