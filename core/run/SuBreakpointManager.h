// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuDebugTypes.h"
#include "SuGlobal.h"

#include <QList>
#include <QObject>
#include <QString>

QT_BEGIN_NAMESPACE

/**
 * @class SuBreakpointManager
 * @brief Workspace-level source breakpoints and their persistence.
 *
 * @details Paths are stored absolute and cleaned, so the same file reached through different
 * project views or a symlink-free path has one list. The list is persisted as JSON in QcwSettings
 * (`gusu/debug/breakpoints`), which makes it workspace-wide rather than project-wide. The editor
 * gutter and the debug service are both consumers: the manager is the single owner.
 *
 * The manager does not talk to an adapter. SuDebugService sends the enabled breakpoints with
 * DAP setBreakpoints when a session starts and again after the user edits them.
 */
class GUSU_EXPORT SuBreakpointManager : public QObject
{
    Q_OBJECT
public:
    /// The QcwSettings key holding the JSON array.
    static constexpr QLatin1String SettingsKey { "gusu/debug/breakpoints" };

    explicit SuBreakpointManager(QObject* parent = nullptr);
    ~SuBreakpointManager() override;

    /// Adds a breakpoint at @p path / @p line, or returns the existing breakpoint's id.
    /// @p anchorText is the trimmed source line used for a later reopen/re-anchor pass.
    QString addBreakpoint(const QString& path,
                          int line,
                          const QString& condition = {},
                          const QString& hitCondition = {},
                          const QString& anchorText = {});

    /// Removes one breakpoint; false when the id is unknown.
    bool removeBreakpoint(const QString& id);

    /// Enables or disables one breakpoint; false when the id is unknown.
    bool setEnabled(const QString& id, bool enabled);

    /// Replaces the condition/hit condition of one breakpoint.
    bool setConditions(const QString& id, const QString& condition, const QString& hitCondition);

    /**
     * @brief Moves @p id to @p line, optionally refreshing its anchor text.
     * @details Editor edits call this once per changed line (for example after inserting lines
     * above the breakpoint). Moving onto a line that already has a different breakpoint removes
     * the moving one, because the store keeps at most one breakpoint per path/line.
     * @return False when the id is unknown or the breakpoint was removed by that collision.
     */
    bool setLine(const QString& id, int line, const QString& anchorText = {});

    /**
     * @brief Replaces the anchor text of @p id without moving it.
     * @details Used on save/reopen to keep the source snapshot current. It does not emit
     * changed(), because the anchor does not affect the debugger; breakpointUpdated() still
     * fires.
     */
    bool setAnchorText(const QString& id, const QString& anchorText);

    /// Adds the breakpoint when absent, removes it when present; returns its id, or an empty
    /// string after a removal.
    QString toggleBreakpoint(const QString& path, int line, const QString& anchorText = {});

    /// Removes every breakpoint.
    void clear();

    QList<SuBreakpoint> breakpoints() const;
    QList<SuBreakpoint> breakpointsForPath(const QString& path) const;
    bool contains(const QString& path, int line) const;
    bool isEmpty() const;

    /// Reads and writes the QcwSettings entry. The constructor loads; mutations save.
    void load();
    void save() const;

signals:
    void changed();
    void breakpointAdded(const SuBreakpoint& breakpoint);
    void breakpointRemoved(const QString& id);
    void breakpointUpdated(const SuBreakpoint& breakpoint);

private:
    int indexOfId(const QString& id) const;
    int indexOfLine(const QString& path, int line) const;
    static QString normalizedPath(const QString& path);

private:
    QList<SuBreakpoint> mBreakpoints;
};

QT_END_NAMESPACE
