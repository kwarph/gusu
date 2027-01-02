// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuCppWindowTypes.h"
#include "SuWorkbench.h"
#include "SuVersion.h"

#include <QApplication>

int main(int argc, char* argv[])
{
    QApplication app { argc, argv };

    SuWorkbench workbench {
        SuProductInfo { QString(SuCppWindowTypes::ProductId), QString(SuCppWindowTypes::LanguageName),
                        QStringLiteral(":/gusu_cpp/icons/gusu.svg") },
        SuCppWindowTypes::Window, QStringList { QStringLiteral("gusucommon"), QStringLiteral("gusucpp") }
    };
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
