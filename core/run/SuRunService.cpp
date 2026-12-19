// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuRunService.h"

QT_BEGIN_NAMESPACE

SuRunService::SuRunService(QObject* parent) :
    QObject { parent }
{
}

QString SuRunService::serviceName() const
{
    return QStringLiteral("Run");
}

QT_END_NAMESPACE
