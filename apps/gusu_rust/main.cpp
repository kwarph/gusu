// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuRustWindowTypes.h"
#include "SuWorkbench.h"
#include "SuVersion.h"

#include <QApplication>

int main(int argc, char* argv[])
{
    QApplication app { argc, argv };

    SuWorkbench workbench {
        SuProductInfo { QString(SuRustWindowTypes::ProductId), QString(SuRustWindowTypes::LanguageName),
                        QStringLiteral(":/gusu_rust/icons/gusu.svg") },
        SuRustWindowTypes::Window, QStringList { QStringLiteral("gusucommon"), QStringLiteral("gusurust") }
    };
    if (!workbench.initialize(QStringLiteral("gusu_rust"), QStringLiteral("Gusu Rust IDE"), QStringLiteral("gusu.org"),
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
