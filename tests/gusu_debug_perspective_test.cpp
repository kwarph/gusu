// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// The C/C++ Debug perspective layout:
//   upper row: Projects | editors | Variables + Registers
//   lower row: Executables | Debug (Problems, Search Results) | Run + Debugger Console + Break Points
// and the main C++ perspective does not carry the Debug view.

#include "SuConsoleTypes.h"
#include "SuCppPerspectiveTypes.h"
#include "SuCppViewTypes.h"
#include "SuDebugViewTypes.h"
#include "SuNamedFolders.h"
#include "SuOutlineTypes.h"
#include "SuPerspective.h"
#include "SuProblemsTypes.h"
#include "SuRunViewTypes.h"
#include "SuSearchResultsTypes.h"
#include "SuTypeHierarchyTypes.h"
#include "SuVcsViewTypes.h"
#include "SuWindow.h"

#include <QApplication>
#include <QSplitter>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QTextStream>
#include <QThread>

#include <QcwPerspectiveCreator.h>
#include <QcwThemeManager.h>
#include <QcwWindowStyler.h>
#include <QcwPluginLoader.h>
#include <QcwPluginManager.h>
#include <QcwTabFolder.h>
#include <QcwTabFolderContainer.h>
#include <QcwView.h>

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

QcwView* viewOfType(QcwWindow& window, const QString& type)
{
    for (QcwView* view : window.allViews())
    {
        if (view && view->type() == type)
        {
            return view;
        }
    }
    return nullptr;
}

void spin(int ms)
{
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < ms)
    {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        QThread::msleep(5);
    }
}

bool load(const QString& file)
{
    return QcwPluginLoader::loadPlugin(QStringLiteral(GUSU_PLUGIN_DIR) + QLatin1Char { '/' } + file);
}

SuPerspective* createPerspective(SuWindow* window, const QString& type)
{
    auto* creator = pluginManager->getPluginT<QcwPerspectiveCreator>(type);
    if (!creator)
    {
        return nullptr;
    }
    auto* perspective = qobject_cast<SuPerspective*>(creator->create(window));
    if (!perspective)
    {
        return nullptr;
    }
    perspective->createInitialLayout();
    window->openPerspective(perspective);
    return perspective;
}
} // namespace

int main(int argc, char** argv)
{
    QApplication app { argc, argv };
    QCoreApplication::setApplicationName(QStringLiteral("gusu-debug-perspective-test"));

    QcwThemeManager* themes = QcwThemeManager::instance();
    themes->initialize();

    const QStringList plugins {
        QStringLiteral("libgsdebugservice.so"),    QStringLiteral("libgsdebugview.so"),
        QStringLiteral("libgsvariablesview.so"),   QStringLiteral("libgsregistersview.so"),
        QStringLiteral("libgsbreakpointsview.so"), QStringLiteral("libgsdebugconsole.so"),
        QStringLiteral("libgsrunconsole.so"),      QStringLiteral("libgsexecutablesview.so"),
        QStringLiteral("libgsproblemsview.so"),    QStringLiteral("libgssearchresultsview.so"),
        QStringLiteral("libgsvcshistoryview.so"),  QStringLiteral("libgsvcschangesview.so"),   QStringLiteral("libgsbuildconsole.so"),
        QStringLiteral("libgscppprojectview.so"),
        QStringLiteral("libgsoutline.so"),         QStringLiteral("libgstypehierarchyview.so"),
        QStringLiteral("libgscppperspective.so"),  QStringLiteral("libgscppdebugperspective.so"),
    };
    for (const QString& plugin : plugins)
    {
        check(load(plugin), QStringLiteral("%1 loads").arg(plugin));
    }

    SuWindow window;
    window.setId(QStringLiteral("debug-perspective-test"));
    window.setupUi();

    auto* debug = createPerspective(&window, QString(SuCppPerspectiveTypes::CppDebug));
    check(debug != nullptr, QStringLiteral("the debug perspective is created"));
    if (!debug)
    {
        return 1;
    }

    auto* right = debug->getFolder(SuNamedFolders::Right);
    auto* bottomRight = debug->getFolder(SuNamedFolders::BottomRight);
    auto* bottom = debug->getFolder(SuNamedFolders::Bottom);
    auto* left = debug->getFolder(SuNamedFolders::Left);
    auto* leftBottom = debug->getFolder(SuNamedFolders::LeftBottom);
    check(right && bottomRight && bottom && left && leftBottom,
          QStringLiteral("the layout has the five named folders"));
    check(debug->folderOfViewType(SuCppViewTypes::ProjectView) == left,
          QStringLiteral("C/C++ Projects sits in the left column"));
    check(debug->folderOfViewType(SuRunViewTypes::Executables) == leftBottom,
          QStringLiteral("Executables sits below the project tree"));
    check(debug->folderOfViewType(SuDebugViewTypes::DebugView) == bottom,
          QStringLiteral("Debug sits under the editors"));
    check(debug->folderOfViewType(SuDebugViewTypes::Variables) == right,
          QStringLiteral("Variables sits in the right column"));
    check(debug->folderOfViewType(SuDebugViewTypes::Registers) == right,
          QStringLiteral("Registers shares the Variables folder"));
    check(debug->folderOfViewType(SuTypeHierarchyTypes::View) == right,
          QStringLiteral("Type Hierarchy shares the Variables folder"));
    check(debug->folderOfViewType(SuRunViewTypes::RunConsoleHost) == bottomRight,
          QStringLiteral("Run shares the bottom tool folder"));
    check(debug->folderOfViewType(SuDebugViewTypes::DebuggerConsole) == bottomRight,
          QStringLiteral("Debugger Console shares the bottom tool folder"));
    check(debug->folderOfViewType(SuDebugViewTypes::Breakpoints) == bottomRight,
          QStringLiteral("Break Points shares the bottom tool folder"));
    check(debug->folderOfViewType(SuConsoleTypes::BuildConsole) == bottomRight,
          QStringLiteral("Build Console shares the bottom tool folder"));
    check(debug->folderOfViewType(SuProblemsTypes::Problems) == bottom,
          QStringLiteral("Problems shares the wide Debug folder"));
    check(debug->folderOfViewType(SuSearchResultsTypes::SearchResults) == bottom,
          QStringLiteral("Search Results shares the wide Debug folder"));
    check(debug->folderOfViewType(SuVcsViewTypes::History) == bottom,
          QStringLiteral("History is pre-created in the debug bottom folder"));

    QcwView* variablesView = viewOfType(window, SuDebugViewTypes::Variables);
    QcwView* breakpointsView = viewOfType(window, SuDebugViewTypes::Breakpoints);
    check(right && variablesView && right->currentWidget() == variablesView,
          QStringLiteral("Variables is the default tab of the right column"));
    check(bottomRight && breakpointsView && bottomRight->currentWidget() == breakpointsView,
          QStringLiteral("Break Points is the default tab of the bottom tool folder"));

    // The main C++ perspective keeps its shape but no longer pre-creates Debug.
    auto* main = createPerspective(&window, QString(SuCppPerspectiveTypes::Cpp));
    check(main != nullptr, QStringLiteral("the main perspective is created"));
    if (main)
    {
        check(main->folderOfViewType(SuDebugViewTypes::DebugView) == nullptr,
              QStringLiteral("the main perspective does not carry the Debug view"));
        check(main->folderOfViewType(SuCppViewTypes::ProjectView) != nullptr,
              QStringLiteral("the main perspective still carries the project tree"));
        check(main->folderOfViewType(SuOutlineTypes::Outline) != nullptr &&
                  main->folderOfViewType(SuOutlineTypes::Outline) ==
                      main->folderOfViewType(SuTypeHierarchyTypes::View),
              QStringLiteral("Outline and Type Hierarchy share the right TabFolder"));
    }

    // Real startup order: a fresh window already shows the main perspective, then the user
    // opens the debug perspective. The two folders share single-instance views (the project
    // tree, for one), and seeding the debug splitter sizes must not make both folders place
    // the same pane. A regression here aborts the test instead of only failing a check.
    SuWindow ordered;
    ordered.setId(QStringLiteral("debug-perspective-order"));
    ordered.setupUi();
    // The real flow: the window already has its final geometry when the user opens the debug
    // perspective, so the deferred splitter sizing sees the real extent.
    ordered.resize(1400, 900);
    ordered.show();
    spin(200);
    auto* orderedMain = createPerspective(&ordered, QString(SuCppPerspectiveTypes::Cpp));
    auto* orderedDebug = createPerspective(&ordered, QString(SuCppPerspectiveTypes::CppDebug));
    check(orderedMain != nullptr && orderedDebug != nullptr,
          QStringLiteral("the main perspective followed by the debug perspective is created"));
    spin(300);
    if (orderedMain && orderedDebug)
    {
        check(orderedDebug->folderOfViewType(SuCppViewTypes::ProjectView) ==
                  orderedDebug->getFolder(SuNamedFolders::Left),
              QStringLiteral("the shared project tree stays in the debug left folder"));

        // Requested proportions: 360 px side columns, left column 2:1, middle 2:1 and the two
        // bottom folders 1:1. Allow a few pixels for splitter handles and rounding.
        auto* container = orderedDebug->folderContainer();
        auto* orderedLeft = orderedDebug->getFolder(SuNamedFolders::Left);
        auto* orderedRight = orderedDebug->getFolder(SuNamedFolders::Right);
        auto* orderedBottom = orderedDebug->getFolder(SuNamedFolders::Bottom);
        check(orderedLeft && qAbs(orderedLeft->width() - 360) <= 4,
              QStringLiteral("the left column is 360 px (got %1)").arg(orderedLeft ? orderedLeft->width() : -1));
        check(orderedRight && qAbs(orderedRight->width() - 360) <= 4,
              QStringLiteral("the right column is 360 px (got %1)").arg(orderedRight ? orderedRight->width() : -1));
        if (container && orderedLeft)
        {
            auto* leftSplit = container->parentSplitter(orderedLeft);
            const QList<int> sizes = leftSplit ? leftSplit->sizes() : QList<int> {};
            check(sizes.size() == 2 && qAbs(sizes.at(0) - 2 * sizes.at(1)) <= 20,
                  QStringLiteral("the left column splits 2:1 (got %1:%2)").arg(sizes.value(0)).arg(sizes.value(1)));
        }
        if (container && orderedBottom)
        {
            auto* bottomRow = container->parentSplitter(orderedBottom);
            if (bottomRow && bottomRow->orientation() == Qt::Horizontal)
            {
                const QList<int> sizes = bottomRow->sizes();
                check(sizes.size() == 2 && qAbs(sizes.at(0) - sizes.at(1)) <= 4,
                      QStringLiteral("the two bottom folders split 1:1 (got %1:%2)")
                          .arg(sizes.value(0))
                          .arg(sizes.value(1)));
                auto* centerSplit = container->parentSplitter(bottomRow);
                const QList<int> vertical = centerSplit ? centerSplit->sizes() : QList<int> {};
                check(centerSplit && centerSplit->orientation() == Qt::Vertical && vertical.size() == 2 &&
                          qAbs(vertical.at(0) - 2 * vertical.at(1)) <= 20,
                      QStringLiteral("the middle splits 2:1 above the bottom row (got %1:%2)")
                          .arg(vertical.value(0))
                          .arg(vertical.value(1)));
            }
        }

        // The debug side columns must keep their widths when the theme renderer changes.
        {
            const QString currentTheme = themes->currentTheme();
            const QString otherTheme =
                currentTheme == QStringLiteral("QcwDark") ? QStringLiteral("QcwLight") : QStringLiteral("QcwDark");
            if (themes->hasTheme(otherTheme))
            {
                const int leftBefore = orderedLeft ? orderedLeft->width() : -1;
                const int rightBefore = orderedRight ? orderedRight->width() : -1;
                check(themes->changeTheme(otherTheme), QStringLiteral("the other theme applies to the debug layout"));
                spin(300);
                check(orderedLeft && orderedLeft->width() == leftBefore && orderedRight &&
                          orderedRight->width() == rightBefore,
                      QStringLiteral("the debug layout sizes survive a theme switch (left %1->%2, right %3->%4)")
                          .arg(leftBefore)
                          .arg(orderedLeft ? orderedLeft->width() : -1)
                          .arg(rightBefore)
                          .arg(orderedRight ? orderedRight->width() : -1));
            }
        }

        // Resizing and switching perspectives must not resurrect the shared-pane loop.
        for (int round = 0; round < 3; ++round)
        {
            ordered.resize(1100 + round * 100, 760 + round * 60);
            spin(80);
            ordered.setCurrentPerspective(orderedMain->id());
            spin(120);
            ordered.setCurrentPerspective(orderedDebug->id());
            spin(120);
        }
        check(orderedDebug->folderOfViewType(SuCppViewTypes::ProjectView) ==
                  orderedDebug->getFolder(SuNamedFolders::Left),
              QStringLiteral("the shared project tree stays in the debug left folder after switching"));
        // Build and Run consoles are single-instance views shared by both perspectives; adding
        // them to the debug tool folder must not take them out of the main bottom folder.
        check(orderedDebug->folderOfViewType(SuConsoleTypes::BuildConsole) != nullptr,
              QStringLiteral("Build Console stays in the debug tool folder"));
        check(orderedMain->folderOfViewType(SuConsoleTypes::BuildConsole) != nullptr,
              QStringLiteral("Build Console stays in the main bottom folder too"));
        check(orderedDebug->folderOfViewType(SuRunViewTypes::RunConsoleHost) != nullptr,
              QStringLiteral("Run console stays in the debug tool folder"));
        check(orderedMain->folderOfViewType(SuRunViewTypes::RunConsoleHost) != nullptr,
              QStringLiteral("Run console stays in the main bottom folder too"));

        // Shared panes must not stay visible when another tab is current. The Search Results
        // panel is shared by both perspectives and carries its own status label; a stale page
        // here is the bottom-panel mismatch seen after switching perspectives and tabs.
        const auto onlyCurrentPaneVisible = [&](QcwTabFolder* folder, const QString& label)
        {
            int visible = 0;
            QStringList visibleNames;
            for (int i = 0; folder && i < folder->count(); ++i)
            {
                QWidget* pane = folder->tabPane(i);
                if (pane && pane->isVisible())
                {
                    ++visible;
                    visibleNames.append(folder->tabText(i));
                }
            }
            check(folder && visible == (folder->count() > 0 ? 1 : 0) &&
                      (folder->count() == 0 || folder->currentWidget()->isVisible()),
                  QStringLiteral("%1 shows exactly its current pane (visible: %2)")
                      .arg(label, visibleNames.join(QStringLiteral(", "))));
        };

        if (auto* mainBottom = orderedMain->getFolder(SuNamedFolders::Bottom))
        {
            QcwView* search = orderedMain->folderOfViewType(SuSearchResultsTypes::SearchResults) ?
                                  viewOfType(ordered, SuSearchResultsTypes::SearchResults) :
                                  nullptr;
            QcwView* changes = viewOfType(ordered, SuVcsViewTypes::Changes);
            QcwView* run = viewOfType(ordered, SuRunViewTypes::RunConsoleHost);
            if (search && changes && run)
            {
                auto* debugBottom = orderedDebug->getFolder(SuNamedFolders::Bottom);
                ordered.setCurrentPerspective(orderedMain->id());
                spin(120);
                mainBottom->setCurrentIndex(mainBottom->indexOf(search));
                spin(80);
                if (debugBottom)
                {
                    debugBottom->setCurrentIndex(debugBottom->indexOf(search));
                }
                ordered.setCurrentPerspective(orderedDebug->id());
                spin(120);
                ordered.setCurrentPerspective(orderedMain->id());
                spin(120);
                onlyCurrentPaneVisible(mainBottom, QStringLiteral("main bottom with Search Results current in both"));

                // Maximizing and restoring the shared bottom folder reparents panes between
                // the page and the folder; the non-current ones must not come back visible.
                mainBottom->maximize();
                spin(150);
                mainBottom->maximize();
                spin(150);

                mainBottom->setCurrentIndex(mainBottom->indexOf(changes));
                spin(80);
                check(!search->isVisible(), QStringLiteral("Search Results is hidden after switching to Changes"));
                search->show();
                spin(60);
                check(!search->isVisible(),
                      QStringLiteral("a non-current shared pane cannot be shown over the active tab"));
                onlyCurrentPaneVisible(mainBottom, QStringLiteral("main bottom after Search Results -> Changes"));

                ordered.setCurrentPerspective(orderedDebug->id());
                spin(120);
                if (debugBottom)
                {
                    debugBottom->setCurrentIndex(debugBottom->indexOf(search));
                    spin(80);
                }
                ordered.setCurrentPerspective(orderedMain->id());
                spin(120);
                onlyCurrentPaneVisible(mainBottom, QStringLiteral("main bottom after Debug -> C/C++"));

                mainBottom->setCurrentIndex(mainBottom->indexOf(run));
                spin(80);
                check(!search->isVisible(), QStringLiteral("Search Results is hidden after switching to Run"));
                check(!changes->isVisible(), QStringLiteral("Changes is hidden after switching to Run"));
                onlyCurrentPaneVisible(mainBottom, QStringLiteral("main bottom after switching to Run"));
            }
        }
    }

    // The main C++ perspective seeds its own default sizes: 360 px side columns and a 300 px
    // bottom row, with ProjectView above Executables at 2:1.
    {
        SuWindow sized;
        sized.setId(QStringLiteral("main-perspective-size"));
        sized.setupUi();
        sized.resize(1400, 900);
        sized.show();
        spin(200);
        auto* mainSized = createPerspective(&sized, QString(SuCppPerspectiveTypes::Cpp));
        check(mainSized != nullptr, QStringLiteral("the sized main perspective is created"));
        spin(300);
        if (mainSized)
        {
            auto* container = mainSized->folderContainer();
            auto* left = mainSized->getFolder(SuNamedFolders::Left);
            auto* right = mainSized->getFolder(SuNamedFolders::Right);
            auto* bottom = mainSized->getFolder(SuNamedFolders::Bottom);
            check(left && qAbs(left->width() - 360) <= 4,
                  QStringLiteral("the main left column is 360 px (got %1)").arg(left ? left->width() : -1));
            check(right && qAbs(right->width() - 360) <= 4,
                  QStringLiteral("the main right column is 360 px (got %1)").arg(right ? right->width() : -1));
            check(bottom && qAbs(bottom->height() - 300) <= 4,
                  QStringLiteral("the main bottom row is 300 px (got %1)").arg(bottom ? bottom->height() : -1));
            if (container && left)
            {
                auto* leftSplit = container->parentSplitter(left);
                const QList<int> sizes = leftSplit ? leftSplit->sizes() : QList<int> {};
                check(sizes.size() == 2 && qAbs(sizes.at(0) - 2 * sizes.at(1)) <= 20,
                      QStringLiteral("the main left column splits 2:1 (got %1:%2)")
                          .arg(sizes.value(0))
                          .arg(sizes.value(1)));
            }

            // A theme switch replaces the folder renderer and the window stylesheet; the
            // splitter sizes must stay as the user left them.
            const QString currentTheme = themes->currentTheme();
            const QString otherTheme =
                currentTheme == QStringLiteral("QcwDark") ? QStringLiteral("QcwLight") : QStringLiteral("QcwDark");
            if (themes->hasTheme(otherTheme))
            {
                const int leftBefore = left ? left->width() : -1;
                const int rightBefore = right ? right->width() : -1;
                const int bottomBefore = bottom ? bottom->height() : -1;
                check(themes->changeTheme(otherTheme), QStringLiteral("the other theme applies"));
                spin(300);
                check(
                    left && left->width() == leftBefore && right && right->width() == rightBefore && bottom &&
                        bottom->height() == bottomBefore,
                    QStringLiteral("the layout sizes survive a theme switch (left %1->%2, right %3->%4, bottom %5->%6)")
                        .arg(leftBefore)
                        .arg(left ? left->width() : -1)
                        .arg(rightBefore)
                        .arg(right ? right->width() : -1)
                        .arg(bottomBefore)
                        .arg(bottom ? bottom->height() : -1));

                // A user-resized layout must also survive; it may not be reset to the
                // defaults or to a minimum. Use asymmetric sizes in all three directions.
                auto* leftColumn = container ? container->parentSplitter(left) : nullptr;
                auto* root = leftColumn ? container->parentSplitter(leftColumn) : nullptr;
                auto* rightSplit = container ? container->parentSplitter(right) : nullptr;
                auto* bottomSplit = container ? container->parentSplitter(bottom) : nullptr;
                if (root && rightSplit && bottomSplit)
                {
                    root->setSizes({ 470, root->width() - 470 });
                    rightSplit->setSizes({ rightSplit->width() - 430, 430 });
                    bottomSplit->setSizes({ bottomSplit->height() - 340, 340 });
                    spin(100);
                    const QList<int> rootBeforeCustom = root->sizes();
                    const QList<int> rightBeforeCustom = rightSplit->sizes();
                    const QList<int> bottomBeforeCustom = bottomSplit->sizes();
                    const QString secondTheme = themes->currentTheme() == QStringLiteral("QcwDark") ?
                                                    QStringLiteral("QcwLight") :
                                                    QStringLiteral("QcwDark");
                    if (themes->changeTheme(secondTheme))
                    {
                        spin(300);
                        const QList<int> rootAfterCustom = root->sizes();
                        const QList<int> rightAfterCustom = rightSplit->sizes();
                        const QList<int> bottomAfterCustom = bottomSplit->sizes();
                        check(rootBeforeCustom == rootAfterCustom && rightBeforeCustom == rightAfterCustom &&
                                  bottomBeforeCustom == bottomAfterCustom,
                              QStringLiteral("user-resized splitter sizes survive a theme switch "
                                             "(root %1->%2, right %3->%4, bottom %5->%6)")
                                  .arg(rootBeforeCustom.value(0))
                                  .arg(rootAfterCustom.value(0))
                                  .arg(rightBeforeCustom.value(1))
                                  .arg(rightAfterCustom.value(1))
                                  .arg(bottomBeforeCustom.value(1))
                                  .arg(bottomAfterCustom.value(1)));
                    }

                    // Changing the window style also changes the splitter handle width
                    // (Framed 1 px, Cards 4 px). Only that overhead may alter the pane sizes.
                    const QList<int> rootBeforeStyle = root->sizes();
                    const QList<int> rightBeforeStyle = rightSplit->sizes();
                    const QList<int> bottomBeforeStyle = bottomSplit->sizes();
                    QcwWindowStyler::instance()->setCurrentStyle(QStringLiteral("Cards"));
                    spin(300);
                    const QList<int> rootAfterStyle = root->sizes();
                    const QList<int> rightAfterStyle = rightSplit->sizes();
                    const QList<int> bottomAfterStyle = bottomSplit->sizes();
                    // The style may need extra space for wider splitter handles or margins;
                    // that space comes from the growing editor area, not from the side columns
                    // and not from a reset to the perspective defaults.
                    check(rootAfterStyle.value(0) == rootBeforeStyle.value(0) &&
                              rightAfterStyle.value(1) == rightBeforeStyle.value(1) &&
                              bottomAfterStyle.value(1) == bottomBeforeStyle.value(1),
                          QStringLiteral("a style change keeps the user sizes and spends extra space on the editor "
                                         "(left %1->%2, right %3->%4, bottom %5->%6)")
                              .arg(rootBeforeStyle.value(0))
                              .arg(rootAfterStyle.value(0))
                              .arg(rightBeforeStyle.value(1))
                              .arg(rightAfterStyle.value(1))
                              .arg(bottomBeforeStyle.value(1))
                              .arg(bottomAfterStyle.value(1)));
                }
            }
        }
    }

    if (failures == 0)
    {
        QTextStream { stdout } << "passed\n";
    }
    return failures == 0 ? 0 : 1;
}
