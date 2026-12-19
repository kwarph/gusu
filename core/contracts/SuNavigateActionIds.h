// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <QLatin1String>

QT_BEGIN_NAMESPACE

/**
 * @struct SuNavigateActionIds
 * @brief Stable ids of the C++ window's Navigate menu, its commands and its lists.
 *
 * @details The menu sits between Edit and Vcs. Its commands split in two families: the editor
 * ones (Go to Line, Switch Header/Source) are handled by the current editor through
 * `SuTextEditor::commandHandlers()`, and the history ones (Back, Forward, Previous Edit, Next
 * Edit) by the window's `SuNavigationHistory`. Go to Definition keeps the existing id
 * `gusu/Edit/definition`; it is contributed to this menu with a second contribution id, because a
 * command can appear in more than one menu while contribution ids stay unique.
 */
struct SuNavigateActionIds
{
    /// The C++ window's Navigate menu target, registered under this key.
    static constexpr QLatin1String NavigateMenu { "gusu/Navigate" };

    /// Contribution that puts Go to Definition in the Navigate menu as well as Edit.
    static constexpr QLatin1String DefinitionContribution { "gusu/Navigate/definition" };

    /// Go to Line... (Ctrl+L); handled by the current editor.
    static constexpr QLatin1String GoToLine { "gusu/Navigate/goToLine" };

    /// Switch between a C/C++ header and its source (Ctrl+Tab stays on the editor itself).
    static constexpr QLatin1String SwitchHeaderSource { "gusu/Navigate/switchHeaderSource" };

    /// Back/Forward through the window's navigation history (Alt+Left, Alt+Right).
    static constexpr QLatin1String Back { "gusu/Navigate/back" };
    static constexpr QLatin1String Forward { "gusu/Navigate/forward" };

    /// Previous/Next edit location (Ctrl+Alt+Left, Ctrl+Alt+Right).
    static constexpr QLatin1String PreviousEdit { "gusu/Navigate/previousEdit" };
    static constexpr QLatin1String NextEdit { "gusu/Navigate/nextEdit" };

    /// The "Recently Visited" and "Recent Edits" submenus, filled when the menu opens.
    static constexpr QLatin1String RecentVisitedMenu { "gusu/Navigate/RecentVisited" };
    static constexpr QLatin1String RecentEditsMenu { "gusu/Navigate/RecentEdits" };
};

QT_END_NAMESPACE
