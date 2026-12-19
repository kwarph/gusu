// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <QObject>
#include <QString>

QT_BEGIN_NAMESPACE

/**
 * @class SuVcsChangesTarget
 * @brief What the rest of the application may ask of the window's Changes panel.
 *
 * @details The Changes panel lives in the `gsvcschangesview` plugin. Core code (the window's
 * Vcs menu) needs the repository of the panel's current row/selection when the panel is the
 * current view, so a multi-repository workspace has an unambiguous command target without
 * going back to the project tree. It must not link the plugin or include the concrete view
 * header; the view implements this interface with `Q_INTERFACES`.
 *
 * The interface deliberately stays small: the model, the actions, the status line and the
 * service error are the creator's and the panel's own business. A consumer that needs them
 * can find the child widgets/models through their stable object names, exactly like a user
 * of any other plugin view.
 */
class SuVcsChangesTarget
{
public:
    virtual ~SuVcsChangesTarget() = default;

    /// The repository root of the current row/selection, or an empty string.
    virtual QString currentRepositoryRoot() const = 0;
};

QT_END_NAMESPACE

#define SuVcsChangesTarget_iid "org.gusu.SuVcsChangesTarget/1.0"

Q_DECLARE_INTERFACE(SuVcsChangesTarget, SuVcsChangesTarget_iid)
