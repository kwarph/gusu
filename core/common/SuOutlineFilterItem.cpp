// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuOutlineFilterItem.h"

#include <QcwSettings.h>

QT_BEGIN_NAMESPACE

bool isOutlineFilterEnabled(const QString& settingKey)
{
    if (settingKey.isEmpty())
    {
        return true;
    }

    const QSettings settings = QcwSettings::get();
    return settings.value(settingKey, true).toBool();
}

void setOutlineFilterEnabled(const QString& settingKey, bool enabled)
{
    if (settingKey.isEmpty())
    {
        return;
    }

    QSettings settings = QcwSettings::get();
    settings.setValue(settingKey, enabled);
}

QT_END_NAMESPACE
