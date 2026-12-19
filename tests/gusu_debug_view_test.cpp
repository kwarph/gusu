// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// The split debug views, driven by the fake adapter:
// - Debug: single-column threads/frames SuTreeView, run-control actions, relaunch, status;
// - Variables: multi-column SuTreeView; Registers: flat SuTableView;
// - Break Points: the flat workspace breakpoint table;
// - Debugger Console: adapter output and the REPL, without the debuggee's stdout;
// - Run console host: the debuggee's stdout lands there as a "(Debug)" page.

#include "SuBreakpointManager.h"
#include "SuConsole.h"
#include "SuDebugModel.h"
#include "SuDebugSession.h"
#include "SuDebugService.h"
#include "SuDebugViewTypes.h"
#include "SuProjectManager.h"
#include "SuServices.h"
#include "SuWorkspacePaths.h"
#include "TestProjectCreator.h"

#include <QAbstractButton>
#include <QAbstractItemModel>
#include <QAction>
#include <QApplication>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFileInfo>
#include <QIcon>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSettings>
#include <QStandardPaths>
#include <QTextStream>
#include <QThread>
#include <QToolBar>
#include <QTableView>
#include <QTimer>
#include <QTemporaryDir>
#include <QTreeView>
#include <QTreeWidget>

#include "QcwTableProxyModel.h"
#include "SuTableView.h"

#include <QcwPluginLoader.h>
#include <QcwTreeProxyModel.h>
#include <QcwPluginManager.h>
#include <QcwSettings.h>
#include <QcwTabFolder.h>
#include <QcwView.h>
#include <QcwViewCreator.h>

#include <functional>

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

/// True when the rendered icon has a pixel in the green or red family. The debug tool bar uses
/// the same fixed process colors as the Run console, so these checks pin the palette-independent
/// Continue (green) and Stop (red) icons.
bool hasStateColor(const QIcon& icon, Qt::GlobalColor family)
{
    const QImage image = icon.pixmap(16, 16).toImage().convertToFormat(QImage::Format_ARGB32);
    for (int y = 0; y < image.height(); ++y)
    {
        for (int x = 0; x < image.width(); ++x)
        {
            const QColor color = image.pixelColor(x, y);
            if (color.alpha() == 0)
            {
                continue;
            }
            if (family == Qt::green && color.green() > 90 && color.green() > color.red() + 30 &&
                color.green() > color.blue() + 30)
            {
                return true;
            }
            if (family == Qt::red && color.red() > 150 && color.red() > color.green() + 50 &&
                color.red() > color.blue() + 50)
            {
                return true;
            }
        }
    }
    return false;
}

bool waitFor(const std::function<bool()>& predicate, int timeoutMs = 5000)
{
    QElapsedTimer timer;
    timer.start();
    while (!predicate())
    {
        if (timer.elapsed() > timeoutMs)
        {
            return false;
        }
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
        QThread::msleep(5);
    }
    return true;
}

QcwView* createView(const QString& type, const QString& label)
{
    auto* creator = pluginManager->getPluginT<QcwViewCreator>(type);
    check(creator != nullptr, QStringLiteral("the %1 creator is registered").arg(label));
    if (!creator)
    {
        return nullptr;
    }
    QcwView* view = creator->create(nullptr, true);
    check(view != nullptr, QStringLiteral("the %1 view is created").arg(label));
    if (view)
    {
        view->resize(700, 400);
        view->show();
    }
    return view;
}

/// The debug models live in the view plugins now, so the test can only check the class name of
/// the object the plugin created; it must not link their symbols.
bool modelIs(const QAbstractItemModel* model, const QString& className)
{
    return model && className == QString::fromLatin1(model->metaObject()->className());
}

/// First top-level row whose name column shows @p name (the models' own index helpers are
/// plugin-private, so the test walks the rows through the generic model API).
QModelIndex topLevelIndex(const QAbstractItemModel* model, const QString& name)
{
    if (!model)
    {
        return {};
    }
    for (int row = 0; row < model->rowCount(); ++row)
    {
        const QModelIndex index = model->index(row, 0);
        if (index.data(Qt::DisplayRole).toString() == name)
        {
            return index;
        }
    }
    return {};
}

/// First child of @p parent whose name column shows @p name.
QModelIndex childIndex(const QAbstractItemModel* model, const QModelIndex& parent, const QString& name)
{
    if (!model || !parent.isValid())
    {
        return {};
    }
    for (int row = 0; row < model->rowCount(parent); ++row)
    {
        const QModelIndex index = model->index(row, 0, parent);
        if (index.data(Qt::DisplayRole).toString() == name)
        {
            return index;
        }
    }
    return {};
}
} // namespace

int main(int argc, char** argv)
{
    QApplication app { argc, argv };
    QCoreApplication::setApplicationName(QStringLiteral("gusu-debug-view-test"));
    QCoreApplication::setOrganizationName(QStringLiteral("gusu"));

    const QString workspaceName = QStringLiteral("debug-view-test-%1").arg(QCoreApplication::applicationPid());
    QString workspaceError;
    check(SuWorkspacePaths::ensure(workspaceName, &workspaceError),
          QStringLiteral("the debug workspace is created: %1").arg(workspaceError));
    TestProjectCreator projectCreator;
    check(QcwPluginManager::instance()->registerPlugin(&projectCreator),
          QStringLiteral("the debug project creator is registered"));
    check(SuProjectManager::instance()->initialize(workspaceName, &workspaceError),
          QStringLiteral("the project manager opens the debug workspace: %1").arg(workspaceError));

    const QString python = QStandardPaths::findExecutable(QStringLiteral("python3"));
    const QString script = QStringLiteral(GUSU_SOURCE_DIR) + QStringLiteral("/tests/fake_dap_adapter.py");
    if (python.isEmpty() || !QFileInfo::exists(script))
    {
        QTextStream { stdout } << "skip: python3 or the fake adapter is unavailable\n";
        return 77;
    }

    const QString pluginDirectory = QStringLiteral(GUSU_PLUGIN_DIR);
    const QStringList plugins {
        QStringLiteral("/libgsdebugservice.so"),    QStringLiteral("/libgsdebugview.so"),
        QStringLiteral("/libgsvariablesview.so"),   QStringLiteral("/libgsregistersview.so"),
        QStringLiteral("/libgsbreakpointsview.so"), QStringLiteral("/libgsdebugconsole.so"),
        QStringLiteral("/libgsrunconsole.so"),
    };
    for (const QString& plugin : plugins)
    {
        check(QcwPluginLoader::loadPlugin(pluginDirectory + plugin), QStringLiteral("%1 loads").arg(plugin.mid(1)));
    }

    QSettings settings = QcwSettings::get();
    settings.setValue(QStringLiteral("gusu/debug/adapter"), python);
    settings.setValue(QStringLiteral("gusu/debug/adapterArguments"),
                      QStringList { script, QStringLiteral("--stop-on-step") });
    settings.sync();

    QString error;
    check(SuServices::startEager(&error), QStringLiteral("the eager services start: %1").arg(error));
    auto* service = SuServices::get<SuDebugService>();
    check(service != nullptr, QStringLiteral("the debug service is reachable"));
    if (!service)
    {
        SuServices::shutdown();
        return 1;
    }

    QcwView* debugView = createView(QString(SuDebugViewTypes::DebugView), QStringLiteral("Debug"));
    QcwView* variablesView = createView(QString(SuDebugViewTypes::Variables), QStringLiteral("Variables"));
    QcwView* registersView = createView(QString(SuDebugViewTypes::Registers), QStringLiteral("Registers"));
    QcwView* breakpointsView = createView(QString(SuDebugViewTypes::Breakpoints), QStringLiteral("Break Points"));
    QcwView* consoleView = createView(QString(SuDebugViewTypes::DebuggerConsole), QStringLiteral("Debugger Console"));
    QcwView* runHost = createView(QStringLiteral("gusu.SuRunConsoleHost"), QStringLiteral("Run console"));
    if (!debugView || !variablesView || !registersView || !breakpointsView || !consoleView || !runHost)
    {
        SuServices::shutdown();
        return 1;
    }
    QCoreApplication::processEvents();

    auto* debugTree = debugView->findChild<QTreeView*>(QStringLiteral("debugThreads"));
    auto* debugProxy = qobject_cast<QcwTreeProxyModel*>(debugTree ? debugTree->model() : nullptr);
    auto* threadsModel = debugProxy ? debugProxy->sourceModel() : nullptr;
    auto* variablesTree = variablesView->findChild<QTreeView*>(QStringLiteral("debugVariablesTree"));
    auto* variablesProxy = qobject_cast<QcwTreeProxyModel*>(variablesTree ? variablesTree->model() : nullptr);
    auto* variablesModel = variablesProxy ? variablesProxy->sourceModel() : nullptr;
    auto* registersTable = registersView->findChild<QTableView*>(QStringLiteral("debugRegistersTable"));
    auto* registersProxy = qobject_cast<QcwTableProxyModel*>(registersTable ? registersTable->model() : nullptr);
    auto* registersModel = registersProxy ? registersProxy->sourceModel() : nullptr;
    auto* breakpointsTable = breakpointsView->findChild<QTableView*>(QStringLiteral("debugBreakpointsTable"));
    auto* statusLabel = debugView->findChild<QLabel*>(QStringLiteral("debugStatusLabel"));
    auto* input = consoleView->findChild<QLineEdit*>(QStringLiteral("debugConsoleInput"));
    auto* console = qobject_cast<SuConsole*>(consoleView);
    auto* stop = debugView->findChild<QAction*>(QStringLiteral("debugStop"));
    auto* continueAction = debugView->findChild<QAction*>(QStringLiteral("debugContinue"));
    auto* relaunch = debugView->findChild<QAction*>(QStringLiteral("debugRelaunch"));

    check(debugTree && debugProxy && threadsModel && variablesTree && variablesProxy && variablesModel &&
              registersTable && registersProxy && registersModel && breakpointsTable && statusLabel && input &&
              console && stop && continueAction && relaunch,
          QStringLiteral("the views expose their widgets and actions"));
    check(modelIs(threadsModel, QStringLiteral("SuDebugModel")) &&
              modelIs(variablesModel, QStringLiteral("SuVariablesModel")) &&
              modelIs(registersModel, QStringLiteral("SuRegistersModel")),
          QStringLiteral("the view plugins create their own models"));
    check(!debugView->findChild<QTreeWidget*>(QStringLiteral("debugVariables")) &&
              !debugView->findChild<QLineEdit*>(QStringLiteral("debugCommandInput")),
          QStringLiteral("the Debug view no longer embeds the variables tree or the REPL"));
    check(!stop->isEnabled() && !continueAction->isEnabled() && !relaunch->isEnabled(),
          QStringLiteral("run-control and relaunch start disabled"));
    check(statusLabel->text() == QStringLiteral("No debug session"),
          QStringLiteral("the status starts without a session"));
    service->sessionStarting();
    QCoreApplication::processEvents();
    check(statusLabel->text() == QStringLiteral("Starting debugger...") && stop->isEnabled() &&
              !continueAction->isEnabled(),
          QStringLiteral("the Debug view exposes the adapter starting window and allows Stop"));
    check(threadsModel->columnCount() == 1 && variablesModel->columnCount() == 3 && registersModel->columnCount() == 3,
          QStringLiteral("Debug is single-column, Variables and Registers have three columns"));
    check(debugTree->indentation() == 16 && variablesTree->indentation() == 16,
          QStringLiteral("the debug trees use the shared 16 px indentation"));
    check(debugProxy->sortColumn() == -1 && variablesProxy->sortColumn() == -1,
          QStringLiteral("the non-sortable debug trees have no inherited proxy sort"));
    check(debugTree->frameShape() == QFrame::NoFrame && variablesTree->frameShape() == QFrame::NoFrame &&
              registersTable->frameShape() == QFrame::NoFrame && breakpointsTable->frameShape() == QFrame::NoFrame,
          QStringLiteral("the debug views are borderless"));

    // Break Points is a SuTableView like Problems: the shared base supplies Copy, Export,
    // Adjust Columns and the filters, and the breakpoint actions sit after them in the toolbar.
    check(qobject_cast<SuTableView*>(breakpointsView) != nullptr,
          QStringLiteral("the Break Points view is a SuTableView"));
    auto* breakpointsToolBar = breakpointsView->findChild<QToolBar*>(QStringLiteral("debugBreakpointsToolBar"));
    check(breakpointsToolBar != nullptr, QStringLiteral("the Break Points view has its own toolbar"));
    check(breakpointsView->findChild<QAction*>(QStringLiteral("debugBreakpointsCopy")) != nullptr &&
              breakpointsView->findChild<QAction*>(QStringLiteral("debugBreakpointsExport")) != nullptr &&
              breakpointsView->findChild<QAction*>(QStringLiteral("debugBreakpointsAdjustColumns")) != nullptr,
          QStringLiteral("the Break Points toolbar carries the shared table actions"));
    check(breakpointsView->findChild<QAction*>(QStringLiteral("debugBreakpointsToggle")) != nullptr &&
              breakpointsView->findChild<QAction*>(QStringLiteral("debugBreakpointsEdit")) != nullptr &&
              breakpointsView->findChild<QAction*>(QStringLiteral("debugBreakpointsRemove")) != nullptr &&
              breakpointsView->findChild<QAction*>(QStringLiteral("debugBreakpointsRemoveAll")) != nullptr,
          QStringLiteral("the Break Points toolbar carries the breakpoint actions"));

    // Breakpoints: one flat row per breakpoint, file:line in the first column.
    auto* manager = service->breakpoints();
    manager->clear();
    const QString firstId = manager->addBreakpoint(QStringLiteral("/tmp/fake-a.cpp"), 5, QStringLiteral("i == 1"));
    manager->addBreakpoint(QStringLiteral("/tmp/fake-a.cpp"), 12);
    manager->addBreakpoint(QStringLiteral("/tmp/fake-b.cpp"), 3);
    auto* breakpointModel = breakpointsTable->model();
    check(breakpointModel->rowCount() == 3, QStringLiteral("one table row per breakpoint"));
    check(breakpointModel->index(0, 0).data(Qt::DisplayRole).toString() == QStringLiteral("/tmp/fake-a.cpp:5") &&
              breakpointModel->index(1, 0).data(Qt::DisplayRole).toString() == QStringLiteral("/tmp/fake-a.cpp:12") &&
              breakpointModel->index(2, 0).data(Qt::DisplayRole).toString() == QStringLiteral("/tmp/fake-b.cpp:3"),
          QStringLiteral("the first column merges the workspace path and line"));
    check(breakpointModel->index(0, 1).data(Qt::DisplayRole).toString() == QStringLiteral("i == 1"),
          QStringLiteral("the condition column is filled"));

    // DBG-001: one dialog edits the condition and the hit count; DAP receives both strings.
    breakpointsTable->selectRow(0);
    auto* breakpointEditAction = breakpointsView->findChild<QAction*>(QStringLiteral("debugBreakpointsEdit"));
    check(breakpointEditAction && breakpointEditAction->isEnabled(),
          QStringLiteral("the edit action is enabled for a single selected row"));
    QTimer::singleShot(0, &app, [&]()
    {
        auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
        check(dialog != nullptr, QStringLiteral("the breakpoint editor opens as a modal dialog"));
        if (!dialog)
        {
            return;
        }
        if (auto* condition = dialog->findChild<QLineEdit*>(QStringLiteral("breakpointConditionEdit")))
        {
            condition->setText(QStringLiteral("i > 2"));
        }
        if (auto* hitCount = dialog->findChild<QLineEdit*>(QStringLiteral("breakpointHitCountEdit")))
        {
            hitCount->setText(QStringLiteral(">= 3"));
        }
        if (auto* buttons = dialog->findChild<QDialogButtonBox*>())
        {
            if (QAbstractButton* ok = buttons->button(QDialogButtonBox::Ok))
            {
                ok->click();
            }
        }
    });
    breakpointEditAction->trigger();
    QString editedCondition;
    QString editedHitCount;
    for (const SuBreakpoint& breakpoint : manager->breakpointsForPath(QStringLiteral("/tmp/fake-a.cpp")))
    {
        if (breakpoint.line == 5)
        {
            editedCondition = breakpoint.condition;
            editedHitCount = breakpoint.hitCondition;
        }
    }
    check(editedCondition == QStringLiteral("i > 2") && editedHitCount == QStringLiteral(">= 3"),
          QStringLiteral("the dialog stores the condition and the hit count"));
    check(breakpointModel->index(0, 1).data(Qt::DisplayRole).toString() == QStringLiteral("i > 2") &&
              breakpointModel->index(0, 2).data(Qt::DisplayRole).toString() == QStringLiteral(">= 3"),
          QStringLiteral("the table shows the edited condition and hit count"));
    check(breakpointModel->index(0, 0).data(Qt::CheckStateRole).toInt() == Qt::Checked,
          QStringLiteral("breakpoints start enabled"));
    check(breakpointModel->setData(breakpointModel->index(0, 0), Qt::Unchecked, Qt::CheckStateRole),
          QStringLiteral("a row's check state can be toggled"));
    const QList<SuBreakpoint> fakeA = manager->breakpointsForPath(QStringLiteral("/tmp/fake-a.cpp"));
    bool lineFiveDisabled = false;
    bool lineTwelveEnabled = false;
    for (const SuBreakpoint& breakpoint : fakeA)
    {
        if (breakpoint.line == 5)
        {
            lineFiveDisabled = !breakpoint.enabled;
        }
        else if (breakpoint.line == 12)
        {
            lineTwelveEnabled = breakpoint.enabled;
        }
    }
    check(lineFiveDisabled && lineTwelveEnabled, QStringLiteral("unchecking one row disables only that breakpoint"));
    check(manager->breakpointsForPath(QStringLiteral("/tmp/fake-b.cpp")).first().enabled,
          QStringLiteral("another file's breakpoints stay enabled"));
    manager->setEnabled(firstId, true);
    manager->clear();

    QTemporaryDir projectDirectory;
    SuProject* project = projectCreator.create(QStringLiteral("gusu"),
                                               projectDirectory.path() + QStringLiteral("/gusu"), &workspaceError);
    check(project != nullptr, QStringLiteral("the breakpoint project is created: %1").arg(workspaceError));
    if (project)
    {
        check(SuProjectManager::instance()->add(project).first, QStringLiteral("the breakpoint project is added"));
        const QString projectSource = projectDirectory.path() + QStringLiteral("/gusu/src/main.cpp");
        manager->addBreakpoint(projectSource, 20);
        QCoreApplication::processEvents();
        check(breakpointModel->index(0, 0).data(Qt::DisplayRole).toString() ==
                  QStringLiteral("gusu/src/main.cpp:20"),
              QStringLiteral("the Breakpoint column starts at the project name"));
        manager->clear();
        SuProjectManager::instance()->remove(QStringLiteral("gusu"), false);
    }

    SuDebugLaunchRequest request;
    request.mode = SuDebugLaunchRequest::Mode::Launch;
    request.program = QStringLiteral("/bin/true");
    check(service->startSession(debugView, request), QStringLiteral("the service starts a session"));

    check(waitFor(
              [&]()
    {
        return service->session() && service->session()->threads().size() == 2 && threadsModel->rowCount() == 2;
    }),
          QStringLiteral("the debug tree receives the threads"));
    check(threadsModel->index(0, 0).data(Qt::DisplayRole) == QStringLiteral("main") &&
              threadsModel->index(1, 0).data(Qt::DisplayRole) == QStringLiteral("worker"),
          QStringLiteral("thread names are shown"));
    check(waitFor(
              [&]()
    {
        const QModelIndex thread = topLevelIndex(threadsModel, QStringLiteral("main"));
        if (!thread.isValid() || threadsModel->rowCount(thread) != 1)
        {
            return false;
        }
        // The row starts as a "Loading..." placeholder; wait for the fetched frame itself.
        return threadsModel->index(0, 0, thread)
            .data(Qt::DisplayRole)
            .toString()
            .contains(QStringLiteral("fake.cpp:3"));
    }),
          QStringLiteral("the selected thread shows its frames"));
    const QModelIndex threadIndex = topLevelIndex(threadsModel, QStringLiteral("main"));
    const QModelIndex frameIndex = threadsModel->index(0, 0, threadIndex);
    const QString frameLabel = frameIndex.data(Qt::DisplayRole).toString();
    check(frameLabel.contains(QStringLiteral("main")) && frameLabel.contains(QStringLiteral("fake.cpp:3")) &&
              frameIndex.data(SuDebugModel::LineRole).toInt() == 3,
          QStringLiteral("the single frame cell carries its name and location"));
    check(debugTree->isExpanded(debugProxy->mapFromSource(threadIndex)),
          QStringLiteral("the selected thread is expanded"));

    check(waitFor(
              [&]()
    {
        return statusLabel->text() == QStringLiteral("Stopped at entry");
    }),
          QStringLiteral("the status label follows the stop: %1").arg(statusLabel->text()));
    check(stop->isEnabled() && continueAction->isEnabled() && relaunch->isEnabled(),
          QStringLiteral("stop, continue and relaunch are enabled while stopped"));
    check(hasStateColor(continueAction->icon(), Qt::green), QStringLiteral("Continue uses the Run console's green"));
    check(hasStateColor(stop->icon(), Qt::red), QStringLiteral("Stop uses the Run console's red while active"));
    check(service->lastRequest().program == QStringLiteral("/bin/true"),
          QStringLiteral("the launch request is remembered"));

    // Variables: flat locals (i, obj, ref, *ptr) without a scope parent or a Globals section.
    check(waitFor(
              [&]()
    {
        return variablesModel->rowCount() == 4;
    }),
          QStringLiteral("the Variables model shows the local rows"));
    check(variablesModel->index(0, 0).data(Qt::DisplayRole).toString() == QStringLiteral("i") &&
              variablesModel->index(0, 1).data(Qt::DisplayRole).toString() == QStringLiteral("0") &&
              variablesModel->index(0, 2).data(Qt::DisplayRole).toString() == QStringLiteral("int"),
          QStringLiteral("the name/value/type columns are filled"));
    check(variablesModel->index(2, 2).data(Qt::DisplayRole).toString() == QStringLiteral("Fake"),
          QStringLiteral("a reference row shows the referenced type"));
    check(variablesModel->index(3, 2).data(Qt::DisplayRole).toString() == QStringLiteral("Fake"),
          QStringLiteral("a dereferenced pointer row shows the pointee type"));
    check(variablesProxy->rowCount() == 4 &&
              variablesProxy->index(0, 0).data(Qt::DisplayRole).toString() == QStringLiteral("i") &&
              variablesProxy->index(1, 0).data(Qt::DisplayRole).toString() == QStringLiteral("obj") &&
              variablesProxy->index(2, 0).data(Qt::DisplayRole).toString() == QStringLiteral("ref") &&
              variablesProxy->index(3, 0).data(Qt::DisplayRole).toString() == QStringLiteral("*ptr"),
          QStringLiteral("the non-sortable Variables tree keeps the model order"));
    check(!topLevelIndex(variablesModel, QStringLiteral("globalValue")).isValid(),
          QStringLiteral("the Globals scope is not mixed into the Variables list"));
    const QModelIndex obj = topLevelIndex(variablesModel, QStringLiteral("obj"));
    check(obj.isValid() && variablesModel->rowCount(obj) == 1 &&
              variablesModel->index(0, 0, obj).flags() == Qt::NoItemFlags,
          QStringLiteral("an expandable variable starts with a placeholder row"));
    variablesTree->expand(variablesProxy->mapFromSource(obj));
    check(waitFor(
              [&]()
    {
        return variablesModel->rowCount(obj) == 2 &&
               childIndex(variablesModel, obj, QStringLiteral("member")).isValid() &&
               childIndex(variablesModel, obj, QStringLiteral("nested")).isValid();
    }),
          QStringLiteral("expanding a variable fetches its children"));
    const QModelIndex nested = childIndex(variablesModel, obj, QStringLiteral("nested"));
    variablesTree->expand(variablesProxy->mapFromSource(nested));
    check(waitFor(
              [&]()
    {
        return variablesModel->rowCount(nested) == 1 &&
               variablesModel->index(0, 0, nested).data(Qt::DisplayRole).toString() == QStringLiteral("deep");
    }),
          QStringLiteral("a nested variable can be expanded to a deeper level"));

    const QModelIndex ref = topLevelIndex(variablesModel, QStringLiteral("ref"));
    check(ref.isValid() && variablesModel->rowCount(ref) == 1,
          QStringLiteral("the reference variable starts with a placeholder row"));
    variablesTree->expand(variablesProxy->mapFromSource(ref));
    check(waitFor(
              [&]()
    {
        return variablesModel->rowCount(ref) == 1 &&
               variablesModel->index(0, 0, ref).data(Qt::DisplayRole).toString() == QStringLiteral("member");
    }),
          QStringLiteral("a reference shows the object's fields without a synthetic value row"));

    const QModelIndex pointer = topLevelIndex(variablesModel, QStringLiteral("*ptr"));
    check(pointer.isValid() && variablesModel->rowCount(pointer) == 1,
          QStringLiteral("a pointer is shown as *ptr and starts with a placeholder row"));
    variablesTree->expand(variablesProxy->mapFromSource(pointer));
    check(waitFor(
              [&]()
    {
        return variablesModel->rowCount(pointer) == 1 &&
               variablesModel->index(0, 0, pointer).data(Qt::DisplayRole).toString() == QStringLiteral("member");
    }),
          QStringLiteral("a pointer shows the target's fields without a synthetic value row"));
    check(variablesModel->index(pointer.row(), 1, pointer.parent()).data(Qt::DisplayRole).toString().isEmpty() &&
              variablesModel->index(pointer.row(), 2, pointer.parent()).data(Qt::DisplayRole).toString() ==
                  QStringLiteral("Fake"),
          QStringLiteral("the *ptr row takes the value layer's value and type after expanding"));

    // Expansion state survives a same-frame rebuild (one loop iteration/step). The model drops
    // every row on each stop; the view restores the name paths once the lazy variables arrive.
    const QModelIndex objBefore = topLevelIndex(variablesModel, QStringLiteral("obj"));
    const QModelIndex nestedBefore = childIndex(variablesModel, objBefore, QStringLiteral("nested"));
    check(objBefore.isValid() && variablesTree->isExpanded(variablesProxy->mapFromSource(objBefore)) &&
              nestedBefore.isValid() && variablesTree->isExpanded(variablesProxy->mapFromSource(nestedBefore)),
          QStringLiteral("the nested variable rows are expanded before the rebuild"));
    const QPersistentModelIndex persistentObj = variablesProxy->mapFromSource(objBefore);
    check(persistentObj.isValid(), QStringLiteral("the obj row has a persistent proxy index"));
    SuDebugSession* rebuildSession = service->session();
    check(rebuildSession != nullptr, QStringLiteral("the debug session is available for the rebuild"));
    if (rebuildSession)
    {
        rebuildSession->selectFrame(rebuildSession->currentFrameId());
        check(waitFor(
                  [&]()
        {
            const QModelIndex reloaded = topLevelIndex(variablesModel, QStringLiteral("obj"));
            const QModelIndex reloadedNested = childIndex(variablesModel, reloaded, QStringLiteral("nested"));
            return reloaded.isValid() && variablesTree->isExpanded(variablesProxy->mapFromSource(reloaded)) &&
                   reloadedNested.isValid() &&
                   variablesTree->isExpanded(variablesProxy->mapFromSource(reloadedNested)) &&
                   variablesModel->rowCount(reloadedNested) == 1 &&
                   variablesModel->index(0, 0, reloadedNested).data(Qt::DisplayRole).toString() ==
                       QStringLiteral("deep");
        }),
              QStringLiteral("the expansion state survives a same-frame model rebuild"));
        check(persistentObj.isValid() && persistentObj.data(Qt::DisplayRole).toString() == QStringLiteral("obj"),
              QStringLiteral("the same row is updated in place instead of rebuilding the tree"));
    }

    // The real single-step path: a new stopped event clears the session caches and refetches the
    // scopes. The model must keep the same rows/expansion instead of rebuilding the tree.
    SuDebugSession* stepSession = service->session();
    int stepStops = 0;
    if (stepSession)
    {
        QObject::connect(stepSession, &SuDebugSession::stopped, stepSession, [&stepStops](const QString&)
        {
            ++stepStops;
        });
        check(stepSession->stepOver(), QStringLiteral("the step request is sent"));
        check(waitFor(
                  [&]()
        {
            const QModelIndex reloaded = topLevelIndex(variablesModel, QStringLiteral("obj"));
            const QModelIndex reloadedNested = childIndex(variablesModel, reloaded, QStringLiteral("nested"));
            return stepStops > 0 && persistentObj.isValid() && reloaded.isValid() &&
                   variablesTree->isExpanded(variablesProxy->mapFromSource(reloaded)) &&
                   reloadedNested.isValid() &&
                   variablesTree->isExpanded(variablesProxy->mapFromSource(reloadedNested)) &&
                   variablesModel->rowCount(reloadedNested) == 1;
        }),
              QStringLiteral("a single step updates the same Variables rows in place"));
    }

    // Registers: a flat table over the adapter's register scope.
    check(waitFor(
              [&]()
    {
        return registersModel->rowCount() == 2;
    }),
          QStringLiteral("the Registers model shows the register rows"));
    check(registersModel->index(0, 0).data(Qt::DisplayRole).toString() == QStringLiteral("rax") &&
              registersModel->index(1, 0).data(Qt::DisplayRole).toString() == QStringLiteral("rip") &&
              registersModel->index(0, 1).data(Qt::DisplayRole).toString() == QStringLiteral("0x0") &&
              registersModel->index(0, 2).data(Qt::DisplayRole).toString() == QStringLiteral("long"),
          QStringLiteral("register name/value/type are shown"));

    // Debugger console: adapter output and evaluation, but not the debuggee's stdout.
    check(waitFor(
              [&]()
    {
        return console->text().contains(QStringLiteral("fake launch started"));
    }),
          QStringLiteral("adapter console output reaches the Debugger Console"));
    check(!console->text().contains(QStringLiteral("debuggee says hi")),
          QStringLiteral("the debuggee's stdout is not mixed into the Debugger Console"));
    check(console->text().contains(QStringLiteral("No source file named")),
          QStringLiteral("GDB's stdout breakpoint diagnostics are rerouted to the Debugger Console"));
    input->setText(QStringLiteral("1+1"));
    QMetaObject::invokeMethod(input, "returnPressed", Qt::DirectConnection);
    check(waitFor(
              [&]()
    {
        return console->text().contains(QStringLiteral("= 2 : int"));
    }),
          QStringLiteral("the Debugger Console evaluates an expression"));
    input->setText(QStringLiteral("bad"));
    QMetaObject::invokeMethod(input, "returnPressed", Qt::DirectConnection);
    check(waitFor(
              [&]()
    {
        return console->text().contains(QStringLiteral("Error: evaluation failed"));
    }),
          QStringLiteral("evaluation errors stay in the Debugger Console"));

    // Run console: a "(Debug)" page receives the debuggee's stdout.
    auto* runTabs = runHost->findChild<QcwTabFolder*>(QStringLiteral("runConsoleTabs"));
    auto* runConsole = runHost->findChild<SuConsole*>();
    check(runTabs && runTabs->count() == 1 && runConsole, QStringLiteral("the Run console opens one debug page"));
    if (runTabs)
    {
        check(runTabs->tabText(0).contains(QStringLiteral("(Debug)")),
              QStringLiteral("the page is titled after the program: %1").arg(runTabs->tabText(0)));
    }
    if (runConsole)
    {
        check(waitFor(
                  [&]()
        {
            return runConsole->text().contains(QStringLiteral("debuggee says hi"));
        }),
              QStringLiteral("the debuggee's stdout lands in the Run console"));
        check(!runConsole->text().contains(QStringLiteral("No source file named")),
              QStringLiteral("GDB's breakpoint diagnostics stay out of the Run console"));
    }

    // Relaunch: stop first, then the toolbar action starts the remembered configuration again.
    bool ended = false;
    QObject::connect(service, &SuDebugService::sessionEnded, &app, [&ended]()
    {
        ended = true;
    });
    service->stopSession();
    check(waitFor(
              [&]()
    {
        return ended && !service->isActive();
    }),
          QStringLiteral("the session stops"));
    check(!stop->isEnabled() && !continueAction->isEnabled(),
          QStringLiteral("run-control actions are disabled without a session"));
    check(!hasStateColor(stop->icon(), Qt::red), QStringLiteral("Stop falls back to idle gray without a session"));
    check(!hasStateColor(continueAction->icon(), Qt::green),
          QStringLiteral("Continue falls back to idle gray without a session"));

    // A finished session stays visible as a dimmed snapshot, with its program in the status.
    check(threadsModel->rowCount() == 2, QStringLiteral("the ended session keeps its threads"));
    const QModelIndex endedThread = topLevelIndex(threadsModel, QStringLiteral("main"));
    const QModelIndex endedFrame = threadsModel->index(0, 0, endedThread);
    check(endedThread.isValid() && endedFrame.isValid() &&
              endedFrame.data(Qt::DisplayRole).toString().contains(QStringLiteral("fake.cpp:3")),
          QStringLiteral("the ended session keeps its frames"));
    check(statusLabel->text() == QStringLiteral("Session ended: true"),
          QStringLiteral("the status names the ended session's program: %1").arg(statusLabel->text()));
    check(statusLabel->toolTip().contains(QStringLiteral("/bin/true")),
          QStringLiteral("the status tooltip shows the ended session's full program"));
    check(endedFrame.data(Qt::ForegroundRole).isValid(), QStringLiteral("the retained rows are dimmed"));
    const QModelIndex endedWorker = topLevelIndex(threadsModel, QStringLiteral("worker"));
    check(endedWorker.isValid() && threadsModel->rowCount(endedWorker) == 0,
          QStringLiteral("the snapshot drops stacks that were never fetched"));

    relaunch->trigger();
    check(waitFor(
              [&]()
    {
        return service->isActive() && service->session() && service->session()->threads().size() == 2;
    }),
          QStringLiteral("Relaunch starts the last configuration again"));
    check(waitFor(
              [&]()
    {
        return statusLabel->text() == QStringLiteral("Stopped at entry");
    }),
          QStringLiteral("the relaunched session replaces the ended snapshot"));
    check(!threadsModel->index(0, 0).data(Qt::ForegroundRole).isValid(),
          QStringLiteral("the new session clears the dimmed state"));

    check(waitFor(
              [&]()
    {
        return console->text().contains(QStringLiteral("Debug session ended."));
    }),
          QStringLiteral("the Debugger Console logs the session lifecycle"));

    service->stopSession();
    waitFor([&]()
    {
        return !service->isActive();
    });

    delete consoleView;
    delete breakpointsView;
    delete registersView;
    delete variablesView;
    delete runHost;
    delete debugView;
    QcwPluginManager::instance()->removePlugin(QStringLiteral("gusu.TestProject"));
    QDir { SuWorkspacePaths::pathFor(workspaceName) }.removeRecursively();
    SuServices::shutdown();
    if (failures == 0)
    {
        QTextStream { stdout } << "passed\n";
    }
    return failures == 0 ? 0 : 1;
}
