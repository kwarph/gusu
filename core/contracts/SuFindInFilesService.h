// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"

QT_BEGIN_NAMESPACE

class QWidget;

/**
 * @class SuFindInFilesService
 * @brief The entry point the window command uses to open Find in Files.
 *
 * @details Find in Files is a producer-side feature: the dialog, its query options and the
 * scan engine live in the search plugin. The window only knows this capability, so
 * SuWindow.cpp does not include the dialog and the search plugin never reaches into window
 * internals. The provider creates one modeless dialog per window and never caches the window
 * or the dialog pointer.
 *
 * The contract is a pure capability, like SuSearchResultsService; the implementation also
 * derives SuService and is registered Eager by the search plugin under this type.
 * @p origin is the widget that asked (normally the SuWindow); the implementation resolves the
 * owning window itself and does nothing when it cannot.
 */
class GUSU_EXPORT SuFindInFilesService
{
public:
    virtual ~SuFindInFilesService() = default;

    /// Opens or raises the window's Find in Files dialog. Requires at least one open project.
    virtual void showFindInFilesDialog(QWidget* origin) = 0;
};

QT_END_NAMESPACE
