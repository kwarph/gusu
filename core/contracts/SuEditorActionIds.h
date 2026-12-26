// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <QLatin1String>

QT_BEGIN_NAMESPACE

/**
 * @struct SuEditorActionIds
 * @brief Stable ids of the language/editor commands a C++ editor contributes.
 *
 * @details The command metadata and Edit-menu contributions are registered by SuWindow; the
 * handler comes from the current view through QcwView::commandHandlers(). The ids follow the
 * application naming convention: path ids use `/`, the name segment is UpperCamel and the
 * action segment lowerCamel.
 *
 * The ids cover Go to Definition, Completion, Find References, Type Hierarchy, Rename, Format
 * and Quick Fix/code actions.
 */
struct SuEditorActionIds
{
    /// Go to Definition (also bound to F12 and Ctrl+Click in the C++ editor).
    static constexpr QLatin1String GoToDefinition { "gusu/Edit/definition" };

    /// Completion (window command default shortcut Ctrl+Shift+Space).
    static constexpr QLatin1String Completion { "gusu/Edit/completion" };

    /// Find References (also bound to Shift+F12 in the C++ editor).
    static constexpr QLatin1String FindReferences { "gusu/Edit/references" };

    /// Open the Type Hierarchy view for the type under the cursor (F4).
    static constexpr QLatin1String TypeHierarchy { "gusu/Edit/typeHierarchy" };

    /// Rename Symbol (F2).
    static constexpr QLatin1String Rename { "gusu/Edit/rename" };

    /// Format the selection, or the whole document without one (Ctrl+Shift+I).
    /// The id keeps the `formatDocument` spelling so existing user bindings remain valid.
    static constexpr QLatin1String Format { "gusu/Edit/formatDocument" };

    /// Quick fixes/refactors at the cursor (Ctrl+.).
    static constexpr QLatin1String CodeActions { "gusu/Edit/codeActions" };

    /// Enlarge the selection to the next tree-sitter node (Shift+Alt+Right).
    static constexpr QLatin1String ExpandSelection { "gusu/Edit/expandSelection" };

    /// Undo one Expand Selection step (Shift+Alt+Left).
    static constexpr QLatin1String ShrinkSelection { "gusu/Edit/shrinkSelection" };

    /// Next problem in the current file (F8).
    static constexpr QLatin1String NextProblem { "gusu/Edit/nextProblem" };

    /// Previous problem in the current file (Shift+F8).
    static constexpr QLatin1String PreviousProblem { "gusu/Edit/previousProblem" };

    /// Collapse every fold range in the current editor.
    static constexpr QLatin1String FoldAll { "gusu/Edit/foldAll" };

    /// Expand every collapsed fold range in the current editor.
    static constexpr QLatin1String UnfoldAll { "gusu/Edit/unfoldAll" };

    /// Collapse only comment ranges (paragraphs and block comments), leaving code folds alone.
    static constexpr QLatin1String FoldComments { "gusu/Edit/foldComments" };

    /// Expand only collapsed comment ranges, leaving code folds alone.
    static constexpr QLatin1String UnfoldComments { "gusu/Edit/unfoldComments" };

    /// Checkable Vim-mode switch; writes `gusu/editor/vim` and republishes the editor settings.
    static constexpr QLatin1String ToggleVimMode { "gusu/Edit/vimMode" };

    /// Checkable soft-wrap switch; writes `gusu/editor/wordWrap`.
    static constexpr QLatin1String ToggleWordWrap { "gusu/Edit/wordWrap" };

    /// Checkable whitespace-visibility switch; writes `gusu/editor/showWhitespace`.
    static constexpr QLatin1String ToggleWhitespace { "gusu/Edit/whitespace" };
};

QT_END_NAMESPACE
