// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"

#include <QString>

QT_BEGIN_NAMESPACE

class QWidget;

/**
 * @struct SuDiffSide
 * @brief One input side of a diff shown through SuDiffService.
 *
 * @details @c text is an explicit snapshot and wins over @c path; when it is empty the provider
 * reads @c path. @c binary marks a side that cannot be shown as text. @c label is display-only
 * (a file name, "HEAD", "working tree", ...).
 */
struct SuDiffSide
{
    QString label;
    QString path;
    QString text;
    bool binary { false };
};

/**
 * @class SuDiffService
 * @brief The host-facing entry point for showing a generic diff.
 *
 * @details The contract is a pure capability, like SuFindInFilesService; the implementation
 * also derives SuService and is registered Eager by the diff plugin under this type. @p origin
 * is the widget that asked (normally the SuWindow); the implementation resolves the owning
 * window itself. VCS does not use this service: it builds its own model/view subclass because
 * it already has the two snapshots.
 */
class GUSU_EXPORT SuDiffService
{
public:
    virtual ~SuDiffService() = default;

    /// Shows @p left against @p right in the window that owns @p origin. Returns false when the
    /// service cannot resolve a window, a side cannot be read, or the view cannot be created.
    virtual bool
    showDiff(QWidget* origin, const SuDiffSide& left, const SuDiffSide& right, const QString& title = {}) = 0;
};

QT_END_NAMESPACE
