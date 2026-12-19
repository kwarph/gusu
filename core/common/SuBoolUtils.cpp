// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuBoolUtils.h"

#include <QRegularExpression>

QT_BEGIN_NAMESPACE

bool SuBoolUtils::asBool(const QString& s)
{
    static const QRegularExpression RE_TRUE("^(1|[Yy][Ee][Ss]|[Oo][Kk]|[Oo][Nn]|[Tt][Rr][Uu][Ee])$");
    return RE_TRUE.match(s).hasMatch();
}

QT_END_NAMESPACE
