// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuWindowCreator.h"

#include <QcwPluginTemplate.h>

QT_BEGIN_NAMESPACE

class SuPythonWindowCreator : public SuWindowCreator
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID "org.gusu.SuWindowCreator" FILE "gspythonwindow.json")
    Q_INTERFACES(SuWindowCreator)
    QCW_PLUGIN_INTERFACE

public:
    SuWindow* create() override;
};

QT_END_NAMESPACE
