// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"
#include "SuVcsDiffView.h"

#include <QString>

QT_BEGIN_NAMESPACE

class QcwPluginManager;
class QcwWindow;

/**
 * @brief Opens or reuses the VCS diff view for one pair of sides.
 *
 * @details The Changes panel and the VCS commands share the mapping "current file -> two
 * snapshots"; this helper owns the window/tab part: it reuses a comparison of the same root,
 * paths and revisions, otherwise creates the view through the `gusu.SuVcsDiffView` creator,
 * gives it a tab and reveals it. The caller builds the sides and labels.
 */
namespace SuVcsDiffOpener
{
GUSU_EXPORT SuVcsDiffView* open(QcwWindow* window,
                                QcwPluginManager* plugins,
                                const QString& diffViewType,
                                const QString& repositoryRoot,
                                const SuVcsDiffView::Side& left,
                                const SuVcsDiffView::Side& right);
}
QT_END_NAMESPACE
