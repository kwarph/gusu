// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuRustWindowCreator.h"

#include "PluginInfo.h"
#include "SuRustWindow.h"

QT_BEGIN_NAMESPACE

QCW_PLUGIN_IMPLEMENT(SuRustWindowCreator, "gusu.SuRustWindow")

SuWindow* SuRustWindowCreator::create()
{
    return new SuRustWindow;
}

QT_END_NAMESPACE
