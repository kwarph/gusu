// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuBoolUtils.h"

#include <QCoreApplication>
#include <QTextStream>

namespace
{

int failures = 0;

void check(bool condition, const QString& message)
{
    QTextStream stream { condition ? stdout : stderr };
    stream << (condition ? "ok: " : "FAIL: ") << message << '\n';
    if (!condition)
    {
        ++failures;
    }
}

} // namespace

int main(int argc, char** argv)
{
    QCoreApplication app { argc, argv };

    for (const char* value : { "1", "yes", "YES", "Yes", "ok", "OK", "on", "ON", "true", "TRUE", "True" })
    {
        check(SuBoolUtils::asBool(QString::fromLatin1(value)), QStringLiteral("'%1' is true").arg(value));
    }
    for (const char* value : { "", "0", "no", "off", "false", "yes ", " true", "2" })
    {
        check(!SuBoolUtils::asBool(QString::fromLatin1(value)), QStringLiteral("'%1' is false").arg(value));
    }

    if (failures == 0)
    {
        QTextStream { stdout } << "passed\n";
    }
    return failures == 0 ? 0 : 1;
}
