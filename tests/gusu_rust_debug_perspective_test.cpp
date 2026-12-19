// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// The Rust Debug perspective: the same named-folder layout as the C/C++ debug perspective, but
// carrying the Rust project view. Also checks that the Rust main perspective stays free of the
// Debug view.

#include "SuConsoleTypes.h"
#include "SuDebugViewTypes.h"
#include "SuNamedFolders.h"
#include "SuOutlineTypes.h"
#include "SuPerspective.h"
#include "SuProblemsTypes.h"
#include "SuRunViewTypes.h"
#include "SuRustPerspectiveTypes.h"
#include "SuRustViewTypes.h"
#include "SuSearchResultsTypes.h"
#include "SuTypeHierarchyTypes.h"
#include "SuVcsViewTypes.h"
#include "SuWindow.h"

#include <QApplication>
#include <QTextStream>

#include <QcwPerspectiveCreator.h>
#include <QcwPluginLoader.h>
#include <QcwPluginManager.h>
#include <QcwTabFolder.h>
#include <QcwThemeManager.h>
#include <QcwView.h>
#include <QcwWindow.h>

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
    QCoreApplication::setApplicationName(QStringLiteral("gusu-rust-debug-perspective-test"));

    QcwThemeManager::instance()->initialize();

    const QStringList plugins {
        QStringLiteral("libgsdebugview.so"),
        QStringLiteral("libgsvariablesview.so"),
        QStringLiteral("libgsregistersview.so"),
        QStringLiteral("libgsbreakpointsview.so"),
        QStringLiteral("libgsdebugconsole.so"),
        QStringLiteral("libgsrunconsole.so"),
        QStringLiteral("libgsexecutablesview.so"),
        QStringLiteral("libgsproblemsview.so"),
        QStringLiteral("libgssearchresultsview.so"),
        QStringLiteral("libgsvcshistoryview.so"),
        QStringLiteral("libgsvcschangesview.so"),
        QStringLiteral("libgsbuildconsole.so"),
        QStringLiteral("libgsrustprojectview.so"),
        QStringLiteral("libgsoutline.so"),
        QStringLiteral("libgstypehierarchyview.so"),
        QStringLiteral("libgsrustperspective.so"),
        QStringLiteral("libgsrustdebugperspective.so"),
    };
    for (const QString& plugin : plugins)
    {
        check(load(plugin), QStringLiteral("%1 loads").arg(plugin));
    }

    SuWindow window;
    window.setId(QStringLiteral("rust-debug-perspective-test"));
    window.setupUi();

    auto* debug = createPerspective(&window, QString(SuRustPerspectiveTypes::RustDebug));
    check(debug != nullptr, QStringLiteral("the Rust debug perspective is created"));
    if (!debug)
    {
        return 1;
    }

    auto* left = debug->getFolder(SuNamedFolders::Left);
    auto* leftBottom = debug->getFolder(SuNamedFolders::LeftBottom);
    auto* right = debug->getFolder(SuNamedFolders::Right);
    auto* bottom = debug->getFolder(SuNamedFolders::Bottom);
    auto* bottomRight = debug->getFolder(SuNamedFolders::BottomRight);
    check(left && leftBottom && right && bottom && bottomRight,
          QStringLiteral("the layout has the five named folders"));
    check(debug->folderOfViewType(SuRustViewTypes::ProjectView) == left,
          QStringLiteral("the Rust project tree sits in the left column"));
    check(debug->folderOfViewType(SuRunViewTypes::Executables) == leftBottom,
          QStringLiteral("Executables sits below the Rust project tree"));
    check(debug->folderOfViewType(SuDebugViewTypes::Variables) == right,
          QStringLiteral("Variables sits in the right column"));
    check(debug->folderOfViewType(SuDebugViewTypes::Registers) == right,
          QStringLiteral("Registers shares the Variables folder"));
    check(debug->folderOfViewType(SuTypeHierarchyTypes::View) == right,
          QStringLiteral("Type Hierarchy shares the Variables folder"));
    check(debug->folderOfViewType(SuDebugViewTypes::DebugView) == bottom,
          QStringLiteral("Debug sits in the bottom folder"));
    check(debug->folderOfViewType(SuDebugViewTypes::Breakpoints) == bottomRight,
          QStringLiteral("Break Points shares the bottom tool folder"));
    check(debug->folderOfViewType(SuDebugViewTypes::DebuggerConsole) == bottomRight,
          QStringLiteral("Debugger Console shares the bottom tool folder"));
    check(debug->folderOfViewType(SuRunViewTypes::RunConsoleHost) == bottomRight,
          QStringLiteral("Run shares the bottom tool folder"));
    check(debug->folderOfViewType(SuConsoleTypes::BuildConsole) == bottomRight,
          QStringLiteral("Build Console shares the bottom tool folder"));
    check(debug->folderOfViewType(SuProblemsTypes::Problems) == bottom,
          QStringLiteral("Problems shares the wide Debug folder"));
    check(debug->folderOfViewType(SuSearchResultsTypes::SearchResults) == bottom,
          QStringLiteral("Search Results shares the wide Debug folder"));
    check(debug->folderOfViewType(SuVcsViewTypes::History) == bottom,
          QStringLiteral("History is pre-created in the debug bottom folder"));

    QcwView* variablesView = viewOfType(window, QString(SuDebugViewTypes::Variables));
    QcwView* breakpointsView = viewOfType(window, QString(SuDebugViewTypes::Breakpoints));
    check(right && variablesView && right->currentWidget() == variablesView,
          QStringLiteral("Variables is the default tab of the right column"));
    check(bottomRight && breakpointsView && bottomRight->currentWidget() == breakpointsView,
          QStringLiteral("Break Points is the default tab of the bottom tool folder"));

    auto* main = createPerspective(&window, QString(SuRustPerspectiveTypes::Rust));
    check(main != nullptr, QStringLiteral("the Rust main perspective is created"));
    if (main)
    {
        check(main->folderOfViewType(SuDebugViewTypes::DebugView) == nullptr,
              QStringLiteral("the Rust main perspective does not carry the Debug view"));
        check(main->folderOfViewType(SuRustViewTypes::ProjectView) != nullptr,
              QStringLiteral("the Rust main perspective still carries the project tree"));
        check(main->folderOfViewType(SuOutlineTypes::Outline) != nullptr &&
                  main->folderOfViewType(SuOutlineTypes::Outline) ==
                      main->folderOfViewType(SuTypeHierarchyTypes::View),
              QStringLiteral("Outline and Type Hierarchy share the right TabFolder"));
    }

    return failures == 0 ? 0 : 1;
}
