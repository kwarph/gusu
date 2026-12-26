// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// The Problems view creator against the real plugin: the view's model follows the process
// store it subscribed to, without the old service in between.

#include "TestPluginPaths.h"
#include "SuProblemManager.h"
#include "SuProblems.h"
#include "SuProblemsModel.h"

#include <QAbstractItemModel>
#include <QAction>
#include <QApplication>
#include <QSettings>
#include <QTableView>
#include <QTextStream>
#include <QToolBar>

#include <QcwSettings.h>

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

SuProblem makeProblem()
{
    SuProblem problem;
    problem.id = QStringLiteral("x");
    problem.path = QStringLiteral("/tmp/a.cpp");
    problem.line = 3;
    problem.column = 2;
    problem.message = QStringLiteral("boom");
    problem.projectName = QStringLiteral("p");
    problem.severity = SuProblemSeverity::Error;
    return problem;
}
} // namespace

int main(int argc, char** argv)
{
    QApplication app { argc, argv };
    QCoreApplication::setApplicationName(QStringLiteral("gusu-problems-view-test"));
    QCoreApplication::setOrganizationName(QStringLiteral("gusu"));
    const QString pluginDirectory = QStringLiteral(GUSU_PLUGIN_DIR);
    check(loadGusuTestPlugin(pluginDirectory + QStringLiteral("/gsproblemsview")),
          QStringLiteral("the problems view plugin loads"));

    auto* creator = QcwPluginManager::instance()->getPluginT<QcwViewCreator>(QStringLiteral("gusu.SuProblemsView"));
    check(creator != nullptr, QStringLiteral("the Problems view creator is registered"));

    problemManager->clearAll();
    {
        QSettings settings = QcwSettings::get();
        settings.setValue(QStringLiteral("gusu/problems/mergeDuplicates"), true);
    }

    QcwView* view = creator ? creator->create(nullptr, true, {}) : nullptr;
    check(view != nullptr, QStringLiteral("the creator builds a Problems view"));
    auto* table = view ? view->findChild<QTableView*>() : nullptr;
    check(table != nullptr && table->model() != nullptr, QStringLiteral("the view exposes its table model"));
    check(table && table->itemDelegateForColumn(SuProblemsModel::Severity) != nullptr &&
              table->itemDelegateForColumn(SuProblemsModel::Severity) !=
                  table->itemDelegateForColumn(SuProblemsModel::Message),
          QStringLiteral("the Severity column has its own icon/text-spacing delegate"));
    check(table && table->model() && table->model()->rowCount() == 0, QStringLiteral("the view starts empty"));

    QToolBar* toolbar = view ? view->topRightToolBar() : nullptr;
    auto* mergeAction = view ? view->findChild<QAction*>(QStringLiteral("problemsMergeDuplicates")) : nullptr;
    auto* copyAction = view ? view->findChild<QAction*>(QStringLiteral("problemsCopy")) : nullptr;
    auto* exportAction = view ? view->findChild<QAction*>(QStringLiteral("problemsExport")) : nullptr;
    auto* adjustAction = view ? view->findChild<QAction*>(QStringLiteral("problemsAdjustColumns")) : nullptr;
    auto* clearAction = view ? view->findChild<QAction*>(QStringLiteral("problemsClear")) : nullptr;
    check(toolbar != nullptr, QStringLiteral("the Problems view contributes a top-right toolbar"));
    check(mergeAction && copyAction && exportAction && adjustAction && clearAction,
          QStringLiteral("the toolbar carries copy, export, adjust-columns, merge and clear actions"));
    check(toolbar && toolbar->toolButtonStyle() == Qt::ToolButtonIconOnly,
          QStringLiteral("the Problems toolbar shows icon buttons"));
    check(copyAction && !copyAction->icon().isNull() && exportAction && !exportAction->icon().isNull() &&
              adjustAction && !adjustAction->icon().isNull() && mergeAction && !mergeAction->icon().isNull() &&
              clearAction && !clearAction->icon().isNull(),
          QStringLiteral("every Problems toolbar action carries a codicon"));
    check(toolbar && mergeAction && toolbar->actions().contains(mergeAction),
          QStringLiteral("the merge action is in the toolbar"));
    check(toolbar && clearAction && toolbar->actions().contains(clearAction),
          QStringLiteral("the clear action is in the toolbar"));
    check(clearAction && !clearAction->isEnabled(), QStringLiteral("clear starts disabled on the empty list"));
    check(mergeAction && mergeAction->isChecked(), QStringLiteral("duplicate merging starts enabled"));
    check(view && view->accessibleName() == QStringLiteral("Problems panel") &&
              table->accessibleName() == QStringLiteral("Problems list") &&
              toolbar->accessibleName() == QStringLiteral("Problems toolbar"),
          QStringLiteral("the panel, list and toolbar expose accessible names"));

    if (table && table->model())
    {
        problemManager->addProblems(QStringLiteral("build/p/1"), { makeProblem() });
        check(table->model()->rowCount() == 1, QStringLiteral("a diagnostic added to the store reaches the view"));

        problemManager->removeProblems(QStringLiteral("build/p/1"));
        check(table->model()->rowCount() == 0, QStringLiteral("removing the owner clears the view"));

        SuProblem buildCopy = makeProblem();
        buildCopy.id = QStringLiteral("build-copy");
        buildCopy.ownerId = QStringLiteral("build/p/1");
        buildCopy.source = QStringLiteral("compiler");
        SuProblem clangdCopy = buildCopy;
        clangdCopy.id = QStringLiteral("clangd-copy");
        clangdCopy.ownerId = QStringLiteral("clangd/a.cpp");
        clangdCopy.source = QStringLiteral("language server");

        problemManager->addProblems(QStringLiteral("build/p/1"), { buildCopy });
        problemManager->addProblems(QStringLiteral("clangd/a.cpp"), { clangdCopy });
        check(table->model()->rowCount() == 1, QStringLiteral("build and clangd duplicates share one Problems row"));
        check(table->model()->index(0, SuProblemsModel::Source).data().toString() == QStringLiteral("compiler"),
              QStringLiteral("the first owner supplies the merged row"));

        mergeAction->setChecked(false);
        check(table->model()->rowCount() == 2, QStringLiteral("turning merging off shows both owner records"));
        check(!QcwSettings::get().value(QStringLiteral("gusu/problems/mergeDuplicates"), true).toBool(),
              QStringLiteral("the merge toggle persists its setting"));
        mergeAction->setChecked(true);
        check(table->model()->rowCount() == 1, QStringLiteral("turning merging back on groups the records again"));

        problemManager->removeProblems(QStringLiteral("build/p/1"));
        check(table->model()->rowCount() == 1 && table->model()->index(0, SuProblemsModel::Source).data().toString() ==
                                                     QStringLiteral("language server"),
              QStringLiteral("the row follows the remaining owner"));

        problemManager->removeProblems(QStringLiteral("clangd/a.cpp"));
        check(table->model()->rowCount() == 0, QStringLiteral("removing the last owner clears the merged row"));

        problemManager->addProblems(QStringLiteral("build/p/1"), { makeProblem() });
        check(clearAction->isEnabled(), QStringLiteral("clear is enabled when the list has rows"));
        clearAction->trigger();
        check(table->model()->rowCount() == 0, QStringLiteral("clear empties the Problems list"));
        check(problemManager->snapshot().problems.isEmpty(), QStringLiteral("clear empties the shared store"));
        QCoreApplication::processEvents();
        check(table->model()->rowCount() == 0, QStringLiteral("clearing does not immediately refill the list"));
        check(!clearAction->isEnabled(), QStringLiteral("clear is disabled again after emptying the list"));

        problemManager->addProblems(QStringLiteral("build/p/1"), { makeProblem() });
        check(table->model()->rowCount() == 1,
              QStringLiteral("a later producer update still reaches the cleared view"));
    }

    problemManager->clearAll();
    delete view;
    return failures == 0 ? 0 : 1;
}
