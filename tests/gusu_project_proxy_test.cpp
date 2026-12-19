// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// Project tree ordering: directories first, then files, both groups ascending by name.

#include "SuProjectModelTypes.h"
#include "SuProjectProxyModel.h"

#include <QCoreApplication>
#include <QStandardItemModel>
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

void appendEntry(QStandardItemModel& model, const QString& name, bool isFile)
{
    auto* item = new QStandardItem { name };
    item->setData(isFile, SuProjectItemRoles::NodeTypeRole);
    model.appendRow(item);
}

QStringList visibleNames(const SuProjectProxyModel& proxy)
{
    QStringList names;
    for (int row = 0; row < proxy.rowCount(); ++row)
    {
        names.append(proxy.index(row, 0).data(Qt::DisplayRole).toString());
    }
    return names;
}

} // namespace

int main(int argc, char** argv)
{
    QCoreApplication app { argc, argv };

    QStandardItemModel source;
    appendEntry(source, QStringLiteral("zfile.txt"), true);
    appendEntry(source, QStringLiteral("adir"), false);
    appendEntry(source, QStringLiteral("Bdir"), false);
    appendEntry(source, QStringLiteral("afile.txt"), true);
    appendEntry(source, QStringLiteral("Zdir"), false);

    SuProjectProxyModel proxy;
    proxy.setSourceModel(&source);
    proxy.setDynamicSortFilter(true);
    proxy.sort(0, Qt::AscendingOrder);

    const QStringList names = visibleNames(proxy);
    check(names == QStringList { QStringLiteral("adir"), QStringLiteral("Bdir"), QStringLiteral("Zdir"),
                                 QStringLiteral("afile.txt"), QStringLiteral("zfile.txt") },
          QStringLiteral("directories sort before files, case-insensitively: %1").arg(names.join(QLatin1Char(','))));

    if (failures == 0)
    {
        QTextStream { stdout } << "passed\n";
    }
    return failures == 0 ? 0 : 1;
}
