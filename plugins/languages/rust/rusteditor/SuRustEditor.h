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
class QcwCommandHandler;
class SuHighlighter;
class SuLspEditorSupport;
class SuOutlineProxyModel;
class SuViewportHighlighter;

/**
 * @class SuRustEditor
 * @brief The Rust editor view: the shared text editor plus tree-sitter and the language service.
 *
 * @details The editor installs the Rust syntax session (highlighting, folds and the syntax-tree
 * Outline) and translates the language-neutral lifecycle hooks into SuLspEditorSupport calls.
 * The language service stays outside SuTextEditor, so a .rs file still opens, edits and saves
 * when no Rust provider is installed.
 *
 * There is no header/source counterpart. A document above the language cap, or a missing/
 * unavailable grammar or query, falls back to the lexical SuRustHighlighter.
 */
class SuRustEditor : public SuTextEditor
{
    Q_OBJECT
public:
    explicit SuRustEditor(QWidget* parent = nullptr);
    ~SuRustEditor() override;

    QHash<QString, QcwCommandHandler*> commandHandlers() const override;

    /**
     * @brief Sets the document whose language context this editor inherits.
     * @details The editor service passes the navigation source as the creator's second
     * argument. It must be set before openPath()/documentOpened(), because that is when the
     * language support opens the document.
     */
    void setLanguageContextPath(const QString& path);

protected:
    void documentOpened(const QString& path) override;
    void documentSnapshotOpened(const QString& path) override;
    SuTextEditor::StringLineBreakMode stringLineBreakMode() const override
    {
        return SuTextEditor::StringLineBreakMode::EscapedNewline;
    }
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
};

QT_END_NAMESPACE
