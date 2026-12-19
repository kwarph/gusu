// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuCppWindowCreator.h"
#include "SuCppWindow.h"
#include "PluginInfo.h"

QT_BEGIN_NAMESPACE

QCW_PLUGIN_IMPLEMENT(SuCppWindowCreator, "gusu.SuCppWindow")

SuWindow* SuCppWindowCreator::create()
{
    return new SuCppWindow;
}

QT_END_NAMESPACE
