// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuBuildService.h"

QT_BEGIN_NAMESPACE

SuBuildService::SuBuildService(QObject* parent) :
    QObject { parent }
{
}

QString SuBuildService::serviceName() const
{
    return QStringLiteral("Build");
}

QT_END_NAMESPACE

QStringList SuBuildService::buildCommandPreview(const QString&, const QString&, SuBuildAction, QString*) const
{
    return {};
}
