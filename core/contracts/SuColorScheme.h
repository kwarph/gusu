// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <QColor>
#include <QCoreApplication>
#include <QHash>
#include <QString>
#include <QcwSettings.h>

QT_BEGIN_NAMESPACE

/**
 * @enum SuColorRole
 * @brief The semantic colors shared by the editor, Problems and VCS surfaces.
 *
 * @details Syntax colors stay in SuEditorTheme's highlight roles. These roles cover the
 * non-syntax accents used for diagnostics, VCS statuses and editor search/occurrence marks.
 * A user override is stored under `gusu/colors/<id>`; absent an override the built-in default
 * is returned.
 */
enum class SuColorRole
{
    ProblemError,
    ProblemWarning,
    ProblemInfo,
    ProblemNote,
    VcsNew,
    VcsModified,
    VcsRenamed,
    VcsDeleted,
    VcsConflicted,
    SearchMatch,
    SearchCurrent,
    Occurrence,
    Count
};

/**
 * @struct SuColorScheme
 * @brief Defaults and user overrides for SuColorRole.
 *
 * @details Header-only because the project tree, the VCS model, the editor and the Problems
 * panel all read the same role table; it owns no state beyond the QcwSettings store. Overrides
 * are a single color applied to both light and dark palettes, matching the existing
 * theme-independent VCS/diagnostic colors.
 */
struct SuColorScheme
{
    static constexpr QLatin1String ChangedTopic { "app/gusu/colorsChanged" };

    static QString id(SuColorRole role)
    {
        switch (role)
        {
        case SuColorRole::ProblemError:
            return QStringLiteral("problem-error");
        case SuColorRole::ProblemWarning:
            return QStringLiteral("problem-warning");
        case SuColorRole::ProblemInfo:
            return QStringLiteral("problem-info");
        case SuColorRole::ProblemNote:
            return QStringLiteral("problem-note");
        case SuColorRole::VcsNew:
            return QStringLiteral("vcs-new");
        case SuColorRole::VcsModified:
            return QStringLiteral("vcs-modified");
        case SuColorRole::VcsRenamed:
            return QStringLiteral("vcs-renamed");
        case SuColorRole::VcsDeleted:
            return QStringLiteral("vcs-deleted");
        case SuColorRole::VcsConflicted:
            return QStringLiteral("vcs-conflicted");
        case SuColorRole::SearchMatch:
            return QStringLiteral("search-match");
        case SuColorRole::SearchCurrent:
            return QStringLiteral("search-current");
        case SuColorRole::Occurrence:
            return QStringLiteral("occurrence");
        case SuColorRole::Count:
            break;
        }
        return {};
    }

    static QString label(SuColorRole role)
    {
        switch (role)
        {
        case SuColorRole::ProblemError:
            return QCoreApplication::translate("SuColorScheme", "Errors");
        case SuColorRole::ProblemWarning:
            return QCoreApplication::translate("SuColorScheme", "Warnings");
        case SuColorRole::ProblemInfo:
            return QCoreApplication::translate("SuColorScheme", "Information");
        case SuColorRole::ProblemNote:
            return QCoreApplication::translate("SuColorScheme", "Notes");
        case SuColorRole::VcsNew:
            return QCoreApplication::translate("SuColorScheme", "New files");
        case SuColorRole::VcsModified:
            return QCoreApplication::translate("SuColorScheme", "Modified files");
        case SuColorRole::VcsRenamed:
            return QCoreApplication::translate("SuColorScheme", "Renamed files");
        case SuColorRole::VcsDeleted:
            return QCoreApplication::translate("SuColorScheme", "Deleted files");
        case SuColorRole::VcsConflicted:
            return QCoreApplication::translate("SuColorScheme", "Conflicted files");
        case SuColorRole::SearchMatch:
            return QCoreApplication::translate("SuColorScheme", "Search matches");
        case SuColorRole::SearchCurrent:
            return QCoreApplication::translate("SuColorScheme", "Current search match");
        case SuColorRole::Occurrence:
            return QCoreApplication::translate("SuColorScheme", "Occurrences");
        case SuColorRole::Count:
            break;
        }
        return {};
    }

    static QColor defaultColor(SuColorRole role)
    {
        switch (role)
        {
        case SuColorRole::ProblemError:
            return QColor { 0xe5484d };
        case SuColorRole::ProblemWarning:
            return QColor { 0xb8860b };
        case SuColorRole::ProblemInfo:
            return QColor { 0x3794ff };
        case SuColorRole::ProblemNote:
            return QColor { 0x8a8a8a };
        case SuColorRole::VcsNew:
            return QColor { 0x2ea043 };
        case SuColorRole::VcsModified:
            return QColor { 0x3d8bfd };
        case SuColorRole::VcsRenamed:
            return QColor { 0xa371f7 };
        case SuColorRole::VcsDeleted:
            return QColor { 0xf85149 };
        case SuColorRole::VcsConflicted:
            return QColor { 0xd96a1f };
        case SuColorRole::SearchMatch:
            return QColor { 0x3d8bfd };
        case SuColorRole::SearchCurrent:
            return QColor { 0xf0a020 };
        case SuColorRole::Occurrence:
            return QColor { 0xb0bec5 };
        case SuColorRole::Count:
            break;
        }
        return {};
    }

    static QColor color(SuColorRole role)
    {
        const auto found = overrides().constFind(static_cast<int>(role));
        return found != overrides().constEnd() ? found.value() : defaultColor(role);
    }

    static bool hasOverride(SuColorRole role)
    {
        return overrides().contains(static_cast<int>(role));
    }

    static void setColor(SuColorRole role, const QColor& color)
    {
        if (role == SuColorRole::Count || !color.isValid())
        {
            return;
        }
        QcwSettings::get().setValue(key(role), color.name(QColor::HexArgb));
        overrides().insert(static_cast<int>(role), color);
    }

    static void clearColor(SuColorRole role)
    {
        QcwSettings::get().remove(key(role));
        overrides().remove(static_cast<int>(role));
    }

    static void clearAll()
    {
        for (int index = 0; index < static_cast<int>(SuColorRole::Count); ++index)
        {
            clearColor(static_cast<SuColorRole>(index));
        }
    }

    static QString key(SuColorRole role)
    {
        return QStringLiteral("gusu/colors/%1").arg(id(role));
    }

private:
    static QHash<int, QColor>& overrides()
    {
        static QHash<int, QColor> cache;
        static bool loaded = false;
        if (!loaded)
        {
            loaded = true;
            const QSettings settings = QcwSettings::get();
            for (int index = 0; index < static_cast<int>(SuColorRole::Count); ++index)
            {
                const auto role = static_cast<SuColorRole>(index);
                const QVariant stored = settings.value(key(role));
                if (!stored.isValid())
                {
                    continue;
                }
                QColor color = stored.value<QColor>();
                if (!color.isValid())
                {
                    color = QColor { stored.toString() };
                }
                if (color.isValid())
                {
                    cache.insert(index, color);
                }
            }
        }
        return cache;
    }
};

QT_END_NAMESPACE
