// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"

#include <QHash>
#include <QList>
#include <QObject>
#include <QString>
#include <QStringList>

QT_BEGIN_NAMESPACE

/**
 * @enum SuProjectFilterTarget
 * @brief What one Project view filter matches.
 *
 * @details @c ClosedProjects is not a name pattern: it hides the row of a project that is
 * closed in the workspace. The other values scope a glob to files, folders or both.
 */
enum class SuProjectFilterTarget
{
    Files,
    Folders,
    Both,
    ClosedProjects
};

/**
 * @struct SuProjectFilterItem
 * @brief One check box of the Project view filter dialog.
 *
 * @details The item describes a built-in category: the stable @c id used as the state key,
 * the label and description shown in the dialog, the name globs it hides, their target and
 * whether a fresh view starts with it enabled. A user can toggle any item; only the enabled
 * state is persisted (in the owning Project view's extra state), so the pattern set stays in
 * code and follows the application.
 */
struct GUSU_EXPORT SuProjectFilterItem
{
    QLatin1String id;
    QString name;
    QString description;
    QStringList patterns;
    SuProjectFilterTarget target { SuProjectFilterTarget::Both };
    bool defaultEnabled { false };
};

/**
 * @class SuProjectFilterState
 * @brief The hard filters of one Project view.
 *
 * @details A Project view's proxy consults this state from
 * QcwTreeProxyModel::isRowExcluded(), so a hidden row is invisible before the dynamic filter
 * bar sees it: it never shows, never expands, and its children are never fetched. The state
 * owns the enabled flags of SuProjectFilterState::items() plus the user's custom name globs
 * and compiles them once into case-insensitive whole-name glob matchers.
 *
 * Every Project view owns its own state, so two windows can filter differently. Nothing is
 * hidden until the user enables an item: a fresh state starts with every built-in item off.
 * The owning SuProjectView persists the flags and custom globs in its extra state, which also
 * means the settings follow the saved window layout instead of a workspace-wide store.
 *
 * apply() changes the whole configuration at once and announces it with
 * aboutToChange()/changed(); the proxy refilters on changed(), and the view uses aboutToChange()
 * to keep its expansion bookkeeping from treating hidden rows as user collapses.
 *
 * @note Matching is name-based: a custom pattern never sees the project-relative path, so a
 * slash in it can never match. A trailing @c / marks a custom pattern as folder-only. The
 * Build output category is additionally scoped to the project root by matchesPath().
 * @see SuProjectProxyModel, SuProjectFilterDialog
 */
class GUSU_EXPORT SuProjectFilterState : public QObject
{
    Q_OBJECT

public:
    explicit SuProjectFilterState(QObject* parent = nullptr);

    /// The built-in filters in dialog order.
    static QList<SuProjectFilterItem> items();

    /// The state of @p id; an item that was never applied uses its default.
    bool isEnabled(const QString& id) const;

    /// Every built-in item's enabled state, keyed by id.
    QHash<QString, bool> enabledItems() const;

    /// The user's custom name globs, in the order they were entered.
    QStringList customPatterns() const;

    /// Whether the row of a closed project is hidden.
    bool hidesClosedProjects() const;

    /**
     * @brief Whether the hard filters hide @p name.
     * @param name File or folder name (never a path).
     * @param isFile True for a file, false for a folder.
     * @details The comparison is a case-insensitive whole-name glob: @c * matches any sequence,
     *          @c ? one character, and the pattern must cover the complete name. Build-output
     *          patterns are top-level only; use matchesPath() to apply that scope.
     */
    bool matchesName(const QString& name, bool isFile) const;

    /**
     * @brief Whether the hard filters hide the entry at @p relativePath.
     * @param relativePath Path relative to the project root, using @c / separators; empty for
     *        the project row itself.
     * @param name The entry's own name.
     * @param isFile True for a file, false for a folder.
     * @details Same as matchesName(), except that the Build output category only matches
     *          entries directly under the project root. A source folder such as
     *          @c core/build is therefore never hidden by that category; only the project's own
     *          top-level build directories (and the generated files inside them, via their
     *          hidden parent) are.
     */
    bool matchesPath(const QString& relativePath, const QString& name, bool isFile) const;

    /**
     * @brief Replaces the whole configuration and announces the change.
     * @param enabled Enabled flag per item id; ids that are missing fall back to the defaults.
     * @param customPatterns Custom name globs; trimmed, empty entries dropped, duplicates ignored.
     * @details Emits aboutToChange() before the new configuration is visible, then changed()
     *          after it is in effect, so a view can guard its expansion state around the
     *          refilter. A configuration equal to the current one emits nothing. Storage is
     *          the owning view's responsibility (its extra state).
     */
    void apply(const QHash<QString, bool>& enabled, const QStringList& customPatterns);

signals:
    /// The configuration is about to change; the current one is still in effect.
    void aboutToChange();

    /// The configuration changed and was stored; proxies have not refiltered yet.
    void changed();

private:
    struct CompiledPattern
    {
        enum class Kind
        {
            Exact,
            Prefix,
            Suffix,
            Contains,
            PrefixSuffix,
            Wildcard
        };

        Kind kind { Kind::Wildcard };
        QString prefix;
        QString suffix;
        QString wildcard;
        SuProjectFilterTarget target { SuProjectFilterTarget::Both };
        bool topLevelOnly { false };
    };

    void compile();
    static CompiledPattern compilePattern(const QString& wildcard);
    static bool matchesPattern(const CompiledPattern& pattern, const QString& name);
    static QStringList normalizedPatterns(const QStringList& patterns);

    QHash<QString, bool> mEnabled;
    QStringList mCustomPatterns;
    QList<CompiledPattern> mPatterns;
    bool mHideClosedProjects { false };
};

QT_END_NAMESPACE
