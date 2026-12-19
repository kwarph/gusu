// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuDebugConsoleViewCreator.h"

#include "PluginInfo.h"
#include "SuDebugConsoleView.h"
#include "SuDebugViewTypes.h"
#include "SuIconNames.h"
#include "SuIcons.h"

#include <QIcon>

QT_BEGIN_NAMESPACE

QString SuDebugConsoleViewCreator::defaultWindowTitle() const
{
    return tr("Debugger Console");
}

QIcon SuDebugConsoleViewCreator::defaultViewIcon() const
{
    return SuIcons::icon(SuIconNames::ViewDebugConsole);
}

bool SuDebugConsoleViewCreator::singleInstancePerWindow() const
{
    return true;
}

QcwView* SuDebugConsoleViewCreator::doCreate(QWidget* parent, const QList<QVariant>& args)
{
    Q_UNUSED(args)
    auto* view = new SuDebugConsoleView { parent };
    view->setupUi(true);
    return view;
}

QCW_PLUGIN_IMPLEMENT(SuDebugConsoleViewCreator, SuDebugViewTypes::DebuggerConsole)

QT_END_NAMESPACE
