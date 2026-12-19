// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <QObject>
#include <QString>

QT_BEGIN_NAMESPACE

/**
 * @class SuVcsHistoryTarget
 * @brief What the rest of the application may ask of the window's History view.
 *
 * @details The History view lives in the `gsvcshistoryview` plugin and is one per window. Core
 * code (the Vcs commands and `SuVcsHistoryOpener`) and other plugins (`SuCppWindow`) need to
 * retarget it and reveal a commit, but they must not link the plugin or include its concrete
 * view header. The view implements this interface with `Q_INTERFACES`, so
 * `qobject_cast<SuVcsHistoryTarget*>(view)` works across the plugin boundary and the only
 * dependency is this header.
 *
 * The interface deliberately stays small: only the target operations and the current target are
 * part of the contract. The presentation widgets, the actions and the transient loading/status
 * state are not; a consumer that needs them can find the child widgets through their stable
 * object names, exactly like a user of any other plugin view.
 */
class SuVcsHistoryTarget
{
public:
    virtual ~SuVcsHistoryTarget() = default;

    /**
     * @brief Shows the history of @p absolutePath in @p repositoryRoot.
     * @details A second call retargets the view; an empty path with a non-empty root asks for
     * the repository-wide history of HEAD. Both empty clear the view.
     */
    virtual void setTarget(const QString& repositoryRoot, const QString& absolutePath) = 0;

    /// Requests the log again, keeping the current commit/file selection when possible.
    virtual void refresh() = 0;

    /// Selects @p commitId, refreshing the log first when it is not loaded yet.
    virtual void revealCommit(const QString& commitId) = 0;

    /// The repository root the view is showing, or an empty string.
    virtual QString repositoryRoot() const = 0;

    /// The absolute file path the view is showing, or an empty string in repository mode.
    virtual QString path() const = 0;
};

QT_END_NAMESPACE

#define SuVcsHistoryTarget_iid "org.gusu.SuVcsHistoryTarget/1.0"

Q_DECLARE_INTERFACE(SuVcsHistoryTarget, SuVcsHistoryTarget_iid)
