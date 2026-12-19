// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuFindInFilesService.h"
#include "SuService.h"

#include <QString>

QT_BEGIN_NAMESPACE

/**
 * @class SuFindInFilesServiceImpl
 * @brief The thin provider that opens or raises a window's Find in Files dialog.
 *
 * @details The dialog, controller and scanner all live in this plugin. This service stores no
 * window or widget: it resolves the origin's window on every call, finds an existing dialog
 * through QObject::findChild and creates one parented to the window when there is none.
 */
class SuFindInFilesServiceImpl : public SuFindInFilesService, public SuService
{
public:
    QString serviceName() const override;

    void showFindInFilesDialog(QWidget* origin) override;
};

QT_END_NAMESPACE
