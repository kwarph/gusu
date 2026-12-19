// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"
#include "SuService.h"

#include <QString>

QT_BEGIN_NAMESPACE

/**
 * @class SuProjectIncludeSync
 * @brief Rewrites include directives when an included project file is renamed.
 *
 * @details Project tree operations report the move after the filesystem changed, so the
 * implementation sees the new path on disk and the old path as the historical spelling.
 * A language plugin owns the syntax policy: the C/C++ plugin updates quoted and angle
 * includes that resolve to the old header. A move that is not an include-bearing file, or a
 * move to a different directory (whose include paths need more than a basename change), is
 * ignored. Failures never roll the filesystem operation back.
 */
class GUSU_EXPORT SuProjectIncludeSync : public SuService
{
public:
    QString serviceName() const override;

    /// @p oldPath moved to @p newPath on disk; rewrite includes that referenced the old path.
    virtual void pathsMoved(const QString& oldPath, const QString& newPath) = 0;
};

QT_END_NAMESPACE
