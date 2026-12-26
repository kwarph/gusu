// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// The Processes view plugin: registry rows and the Stop/Kill actions that reach the producer.

#include "TestPluginPaths.h"
#include "SuProcessRegistry.h"
#include "SuProcessViewTypes.h"

#include <QApplication>
#include <QAction>
#include <QAbstractItemModel>
#include <QTableView>
#include <QTextStream>
#include <QcwPluginLoader.h>
#include <QcwPluginManager.h>
#include <QcwView.h>
#include <QcwViewCreator.h>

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
    QApplication app { argc, argv };
    check(loadGusuTestPlugin(QStringLiteral(GUSU_PLUGIN_DIR "/gsprocessesview")),
          QStringLiteral("the Processes plugin loads"));

    auto* creator = QcwPluginManager::instance()->getPluginT<QcwViewCreator>(QString(SuProcessViewTypes::Processes));
    check(creator != nullptr, QStringLiteral("the Processes view creator is registered"));
    if (!creator)
    {
        return 1;
    }

    std::unique_ptr<QcwView> view { creator->create(nullptr, true) };
    check(view != nullptr, QStringLiteral("the Processes view is created"));
    auto* table = view ? view->findChild<QTableView*>(QStringLiteral("processesTable")) : nullptr;
    auto* stop = view ? view->findChild<QAction*>(QStringLiteral("processesStop")) : nullptr;
    auto* kill = view ? view->findChild<QAction*>(QStringLiteral("processesKill")) : nullptr;
    check(table != nullptr && stop != nullptr && kill != nullptr,
          QStringLiteral("the view has a table and Stop/Kill actions"));
    if (!table)
    {
        return 1;
    }
    check(table->model()->rowCount() == 0, QStringLiteral("the view starts with no processes"));

    bool stopped = false;
    bool forced = false;
    SuProcessInfo info;
    info.kind = SuProcessKind::Run;
    info.label = QStringLiteral("Run: demo");
    info.program = QStringLiteral("/bin/true");
    info.pid = 4242;
    const QString id = SuProcessRegistry::instance()->addProcess(info, [&](bool force)
    {
        stopped = true;
        forced = force;
    });
    check(table->model()->rowCount() == 1, QStringLiteral("a registered process appears in the table"));
    check(table->model()->index(0, 0).data().toString() == QStringLiteral("Run: demo"),
          QStringLiteral("the process label is the first column"));

    table->selectRow(0);
    table->setCurrentIndex(table->model()->index(0, 0));
    QCoreApplication::processEvents();
    check(stop->isEnabled() && kill->isEnabled(), QStringLiteral("Stop and Kill enable for a selected process"));
    stop->trigger();
    check(stopped && !forced, QStringLiteral("Stop uses the graceful callback"));
    stopped = false;
    kill->trigger();
    check(stopped && forced, QStringLiteral("Kill uses the forced callback"));

    SuProcessRegistry::instance()->removeProcess(id);
    check(table->model()->rowCount() == 0, QStringLiteral("a removed process leaves the table"));

    return failures == 0 ? 0 : 1;
}
