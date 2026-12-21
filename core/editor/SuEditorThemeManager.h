// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuEditorTheme.h"
#include "SuGlobal.h"

#include <QLatin1String>
#include <QMap>
#include <QPalette>
#include <QString>
#include <QStringList>

QT_BEGIN_NAMESPACE

/**
 * @class SuEditorThemeManager
 * @brief Registry and selection policy for editor syntax themes.
 *
 * @details One JSON file per theme (`<Name>.theme`). Built-ins come from the Qt resource,
 * bundled themes from `<prefix>/share/gusu/themes/editor`, and user themes from
 * `<AppConfigLocation>/themes/editor`. Later directories override an earlier theme with the same
 * name, so a user file can replace a built-in or bundled theme. The prefix is the parent of the
 * executable directory. The selection follows the UI theme by default and can be pinned to one
 * theme independently. The manager only covers the editor; Problems/VCS/search colors stay in
 * SuColorScheme.
 */
class GUSU_EXPORT SuEditorThemeManager
{
public:
    static constexpr QLatin1String ChangedTopic { "app/gusu/editor/themeChanged" };
    static constexpr QLatin1String FollowUiKey { "gusu/editor/theme/followUi" };
    static constexpr QLatin1String LightThemeKey { "gusu/editor/theme/light" };
    static constexpr QLatin1String DarkThemeKey { "gusu/editor/theme/dark" };
    static constexpr QLatin1String CurrentThemeKey { "gusu/editor/theme/current" };

    static constexpr QLatin1String DefaultLightTheme { "Gusu Light" };
    static constexpr QLatin1String DefaultDarkTheme { "Gusu Dark" };

    static SuEditorThemeManager& instance();

    /// Every registered theme, sorted by display name.
    QStringList themeNames() const;

    bool hasTheme(const QString& name) const;

    /// The theme named @p name; an unknown name falls back to the default light theme.
    SuEditorTheme theme(const QString& name) const;

    bool followUi() const;
    QString lightThemeName() const;
    QString darkThemeName() const;
    QString currentThemeName() const;

    void setFollowUi(bool follow);
    void setLightThemeName(const QString& name);
    void setDarkThemeName(const QString& name);
    void setCurrentThemeName(const QString& name);
    void restoreDefaults();

    /// The theme name selected for @p palette under the current follow/pinned policy.
    QString resolvedThemeName(const QPalette& palette) const;

    /// The concrete theme for @p palette.
    SuEditorTheme current(const QPalette& palette) const;

    /// Re-scans the built-in, bundled and user theme directories.
    void reload();

    /// Publishes ChangedTopic so every open editor reloads its theme.
    static void publishChanged();

private:
    SuEditorThemeManager() = default;
    void ensureLoaded() const;
    void scan() const;
    void addThemeFromFile(const QString& name, const QString& path) const;

    mutable QMap<QString, SuEditorTheme> mThemes;
    mutable bool mLoaded { false };
};

QT_END_NAMESPACE
