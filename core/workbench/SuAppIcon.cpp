// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuAppIcon.h"

#include "SuProductInfo.h"

#include <QApplication>
#include <QCoreApplication>

QT_BEGIN_NAMESPACE

namespace
{
constexpr QLatin1String DefaultIconResource { ":/gusu/icons/gusu.svg" };
} // namespace

QString SuAppIcon::resourcePath()
{
    const QString configured = SuProduct::info().iconResource.trimmed();
    return configured.isEmpty() ? QString { DefaultIconResource } : configured;
}

QIcon SuAppIcon::icon()
{
    return QIcon { resourcePath() };
}

void SuAppIcon::applyToApplication()
{
    if (auto* application = qobject_cast<QApplication*>(QCoreApplication::instance()))
    {
        application->setWindowIcon(icon());
    }
}

QT_END_NAMESPACE
