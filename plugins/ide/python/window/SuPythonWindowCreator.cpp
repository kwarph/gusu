// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuPythonWindowCreator.h"

#include "PluginInfo.h"
#include "SuPythonWindow.h"

QT_BEGIN_NAMESPACE

QCW_PLUGIN_IMPLEMENT(SuPythonWindowCreator, "gusu.SuPythonWindow")

SuWindow* SuPythonWindowCreator::create()
{
    return new SuPythonWindow;
}

QT_END_NAMESPACE
