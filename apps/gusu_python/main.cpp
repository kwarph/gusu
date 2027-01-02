// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuPythonWindowTypes.h"
#include "SuWorkbench.h"
#include "SuVersion.h"

#include <QApplication>

int main(int argc, char* argv[])
{
    QApplication app { argc, argv };

    SuWorkbench workbench {
        SuProductInfo { QString(SuPythonWindowTypes::ProductId), QString(SuPythonWindowTypes::LanguageName),
                        QStringLiteral(":/gusu_python/icons/gusu.svg") },
        SuPythonWindowTypes::Window, QStringList { QStringLiteral("gusucommon"), QStringLiteral("gusupython") }
    };
    if (!workbench.initialize(QStringLiteral("gusu_python"), QStringLiteral("Gusu Python IDE"),
                              QStringLiteral("gusu.org"), QStringLiteral("gusu"), gusuVersion(), true, true))
    {
        return workbench.exitCode();
    }

    if (!workbench.start())
    {
        return workbench.exitCode();
    }

    return app.exec();
}
