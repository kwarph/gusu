// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"

#include <QMap>
#include <QString>

#include <functional>

QT_BEGIN_NAMESPACE

class QcwPreferencesPage;
class QWidget;
class SuProject;

/**
 * @struct SuProjectPreferences
 * @brief Process-wide registry of the pages a project's Properties dialog shows.
 *
 * @details A project page edits sparse overrides in `GusuProject.ini`, so its page instances
 * are created per project and live only while the dialog is open. A plugin registers a
 * factory once; the project view then opens the dialog without knowing any page class, which
 * keeps `project` free of build/editor/debug dependencies.
 *
 * The global `QcwPreferencesManager` stays the registry for process-wide pages; this one is
 * the project-scope counterpart. A page group is unique, and the last registration for a group
 * replaces the earlier factory.
 */
struct GUSU_EXPORT SuProjectPreferences
{
    /// Creates one page for @p project; @p parent is the owner for the page's widgets.
    using PageFactory = std::function<QcwPreferencesPage*(SuProject* project, QWidget* parent)>;

    /// Registers @p factory under @p group (for example `build`). Replaces an earlier factory.
    static void registerPage(const QString& group, PageFactory factory);

    /// True when at least one page factory is registered.
    static bool hasPages();

    /**
     * @brief Creates every registered page for @p project.
     * @return Pages keyed by group; the caller owns them.
     */
    static QMap<QString, QcwPreferencesPage*> createPages(SuProject* project, QWidget* parent = nullptr);

    /**
     * @brief Opens (or raises) the project Properties dialog for @p project.
     * @details One dialog is kept per project name; a second invocation raises the open one.
     * The dialog edits the project's INI file directly and closes non-modally.
     */
    static void showFor(SuProject* project, QWidget* parent = nullptr);
};

QT_END_NAMESPACE
