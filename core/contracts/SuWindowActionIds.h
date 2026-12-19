// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <QLatin1String>

QT_BEGIN_NAMESPACE

/**
 * @struct SuWindowActionIds
 * @brief Stable ids of the commands and menu targets SuWindow publishes.
 *
 * @details These ids are part of the application contract: derived windows, perspectives and
 * plugins use them to contribute commands or to look up their actions. Keep the strings stable;
 * they are written into contributions and command metadata.
 */
struct SuWindowActionIds
{
    // --- File ---------------------------------------------------------------------------

    /// Command that opens a file in the active window (Ctrl+O).
    static constexpr QLatin1String OpenFileCommand { "gusu/File/openFile" };

    /// Contribution id that places Open File... in the File menu.
    static constexpr QLatin1String OpenFileContribution { "gusu/File/openFile" };

    /// Command that compares two files in a diff tab (no default shortcut).
    static constexpr QLatin1String CompareWith { "gusu/File/compareWith" };

    /// Contribution id that places Compare Files... in the File menu.
    static constexpr QLatin1String CompareWithContribution { "gusu/File/compareWith" };

    /// The application's Open Recent Files submenu, filled from the persistent recent list.
    static constexpr QLatin1String OpenRecentMenu { "File/OpenRecent" };

    /// Clears the recent-files list; the last entry of the Open Recent Files submenu.
    static constexpr QLatin1String ClearRecentFiles { "gusu/File/clearRecentFiles" };

    // --- File > New ---------------------------------------------------------------------

    /// Command that opens the New Project dialog.
    static constexpr QLatin1String NewProjectCommand { "gusu/File/newProject" };

    /// Contribution id that places the command in the New submenu.
    static constexpr QLatin1String NewProjectContribution { "gusu/File/New/newProject" };

    /// Command that creates a file in the selected project directory.
    static constexpr QLatin1String NewFileCommand { "gusu/File/newFile" };

    /// Command that creates a folder in the selected project directory.
    static constexpr QLatin1String NewFolderCommand { "gusu/File/newFolder" };

    /// Contribution ids that place the two commands under Project... in the New submenu.
    static constexpr QLatin1String NewFileContribution { "gusu/File/New/newFile" };
    static constexpr QLatin1String NewFolderContribution { "gusu/File/New/newFolder" };

    /// The application submenu under File; filled by contributions.
    static constexpr QLatin1String NewMenu { "File/New" };

    // --- Edit > Find in Files -----------------------------------------------------------

    /// Command that opens the window's Find in Files dialog (Ctrl+Shift+F).
    static constexpr QLatin1String FindInFiles { "gusu/Edit/findInFiles" };

    // --- Help ---------------------------------------------------------------------------

    /// Command that opens the gusu user manual in the system browser.
    static constexpr QLatin1String UserManualCommand { "gusu/Help/userManual" };

    /// Contribution id that places User Manual in the Help menu, before About.
    static constexpr QLatin1String UserManualContribution { "gusu/Help/userManual" };
};

QT_END_NAMESPACE
