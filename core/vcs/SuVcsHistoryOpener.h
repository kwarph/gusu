// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"

#include <QString>

QT_BEGIN_NAMESPACE

class QcwPluginManager;
class QcwWindow;
class SuVcsHistoryTarget;

/**
 * @brief Shows the history of one file, or of the whole repository, in the window's History view.
 *
 * @details The view is a per-window singleton and the C++ perspectives pre-create it in the
 * bottom folder, so the common path is "retarget the existing view and reveal it". A window
 * whose layout does not hold the view (a restored layout written before it existed) gets one
 * created in the shared folder, so the Log command never depends on the layout. An empty
 * @p absolutePath asks for the repository-wide history of HEAD.
 *
 * The view itself lives in the `gsvcshistoryview` plugin. This opener only knows the small
 * SuVcsHistoryTarget interface that the view implements, so core does not link the plugin and
 * does not include the concrete view class.
 */
namespace SuVcsHistoryOpener
{
GUSU_EXPORT SuVcsHistoryTarget* open(QcwWindow* window,
                                     QcwPluginManager* plugins,
                                     const QString& historyViewType,
                                     const QString& repositoryRoot,
                                     const QString& absolutePath);

/// open() with an empty path: the repository-wide history of HEAD.
GUSU_EXPORT SuVcsHistoryTarget* openRepository(QcwWindow* window,
                                               QcwPluginManager* plugins,
                                               const QString& historyViewType,
                                               const QString& repositoryRoot);

/// open() for one file, then select @p commitId once its log answer arrives.
GUSU_EXPORT SuVcsHistoryTarget* openAtCommit(QcwWindow* window,
                                             QcwPluginManager* plugins,
                                             const QString& historyViewType,
                                             const QString& repositoryRoot,
                                             const QString& absolutePath,
                                             const QString& commitId);
} // namespace SuVcsHistoryOpener
QT_END_NAMESPACE
