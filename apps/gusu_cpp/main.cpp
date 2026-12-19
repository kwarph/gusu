// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuCppWindowTypes.h"
#include "SuWorkbench.h"

#include <QApplication>

int main(int argc, char* argv[])
{
    QApplication app { argc, argv };

    SuWorkbench workbench { SuCppWindowTypes::Window };
    if (!workbench.initialize(QStringLiteral("gusu_cpp"), QStringLiteral("Gusu C/C++ IDE"), QStringLiteral("gusu.org"),
                              QStringLiteral("gusu"), QStringLiteral("0.1.0"), true, true))
    {
        return workbench.exitCode();
    }

    if (!workbench.start())
    {
        return workbench.exitCode();
    }

    return app.exec();
}
