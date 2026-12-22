// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuEditorTheme.h"
#include "SuTextEditor.h"

#include <QHash>
#include <QString>

QT_BEGIN_NAMESPACE

class SuViewportHighlighter;

class QAction;
class QMenu;
class QcwCommandHandler;
class SuHighlighter;
class SuLspEditorSupport;
class SuOutlineProxyModel;

/**
 * @class SuCppEditor
 * @brief The C/C++ editor view: the shared text editor plus a language-service collaborator.
 *
 * @details The class translates the text editor's language-neutral lifecycle hooks into
 * SuLspEditorSupport calls, supplies the language command handlers (Go to Definition,
 * Completion and Find References), and creates the C++ Outline model. The language service stays outside SuTextEditor,
 * so the editor keeps working when no C++ language plugin is installed.
 */
class SuCppEditor : public SuTextEditor
{
    Q_OBJECT
public:
    explicit SuCppEditor(QWidget* parent = nullptr);
    ~SuCppEditor() override;

    QHash<QString, QcwCommandHandler*> commandHandlers() const override;

    /**
     * @brief Sets the document whose language context this editor inherits.
     * @details The editor service passes the source of a Go to Definition / include navigation
     * as the creator's second argument. It has to be set before openPath()/documentOpened(),
     * because that is when the language support opens the document.
     */
    void setLanguageContextPath(const QString& path);

protected:
    bool openCounterpart() override;
    bool canOpenCounterpart() const override;
    void documentOpened(const QString& path) override;
    void documentSnapshotOpened(const QString& path) override;
    void documentSaved(const QString& path) override;
    void documentPathChanged(const QString& oldPath, const QString& newPath) override;
    SuOutlineProxyModel* createOutlineModel() override;
    void populateContextMenu(QMenu* menu) override;
    void changeEvent(QEvent* event) override;
    void showEvent(QShowEvent* event) override;
    void retranslateUi() override;

private:
    void installHighlighter();
    void reloadTheme();
    void installSyntaxForDocument();
    void onFormattingFinished(bool applied, bool changed);
    void requestTypeHierarchy();

    SuLspEditorSupport* mSupport { nullptr };
    SuHighlighter* mHighlighter { nullptr };
    SuViewportHighlighter* mViewportHighlighter { nullptr };
    QString mLanguageContextPath;
    SuEditorTheme mTheme;
    bool mThemeDirty { false };
    bool mFormatSavePending { false };
    bool mSavingAfterFormat { false };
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
