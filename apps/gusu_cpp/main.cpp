// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuCppWindowTypes.h"
#include "SuWorkbench.h"
#include "SuVersion.h"

#include <QApplication>

int main(int argc, char* argv[])
{
    QApplication app { argc, argv };

    qputenv("GUSU_IDE_TYPE", "C/C++");

    SuWorkbench workbench { SuCppWindowTypes::Window,
                            QStringList { QStringLiteral("gusucommon"), QStringLiteral("gusucpp") } };
    if (!workbench.initialize(QStringLiteral("gusu_cpp"), QStringLiteral("Gusu C/C++ IDE"), QStringLiteral("gusu.org"),
                              QStringLiteral("gusu"), gusuVersion(), true, true))
    {
        return workbench.exitCode();
    }

    if (!workbench.start())
    {
        return workbench.exitCode();
    }

    return app.exec();
}
