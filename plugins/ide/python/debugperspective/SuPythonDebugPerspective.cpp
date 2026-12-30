// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuPythonDebugPerspective.h"

#include "SuConsoleTypes.h"
#include "SuPythonViewTypes.h"
#include "SuDebugViewTypes.h"
#include "SuNamedFolders.h"
#include "SuProblemsTypes.h"
#include "SuProcessViewTypes.h"
#include "SuRunViewTypes.h"
#include "SuSearchResultsTypes.h"
#include "SuTypeHierarchyTypes.h"
#include "SuVcsViewTypes.h"

#include <QcwTabFolder.h>
#include <QcwTabFolderContainer.h>
#include <QcwView.h>
#include <QcwWindow.h>

#include <QSplitter>
#include <QTimer>

QT_BEGIN_NAMESPACE

SuPythonDebugPerspective::SuPythonDebugPerspective(QcwWindow* window) :
    SuPerspective { window }
{
}

void SuPythonDebugPerspective::createInitialLayout()
{
    SuPerspective::createInitialLayout();

    const auto [projectView, projectIcon] = getOrCreateView(QString(SuPythonViewTypes::ProjectView));
    if (!projectView)
    {
        return;
    }

    // Left column: the project tree on top, the executable list below (2:1). The Executables
    // view is the regular debug entry point, so it must be on screen in this perspective.
    if (auto* leftFolder = getFolder(SuNamedFolders::Left))
    {
        leftFolder->addTab(projectView, projectView->windowTitle(), projectIcon);

        if (auto* executablesFolder = createNamedFolder(SuNamedFolders::LeftBottom, leftFolder, qcw::BottomDockArea))
        {
            const auto [executablesView, executablesIcon] = getOrCreateView(QString(SuRunViewTypes::Executables));
            if (executablesView)
            {
                executablesFolder->addTab(executablesView, executablesView->windowTitle(), executablesIcon);
            }
        }
    }

    // Right column: Variables and Registers as two tabs, full height.
    if (auto* rightFolder = getFolder(SuNamedFolders::Right))
    {
        const auto [variablesView, variablesIcon] = getOrCreateView(QString(SuDebugViewTypes::Variables));
        if (variablesView)
        {
            rightFolder->addTab(variablesView, variablesView->windowTitle(), variablesIcon);
        }

        const auto [registersView, registersIcon] = getOrCreateView(QString(SuDebugViewTypes::Registers));
        if (registersView)
        {
            rightFolder->addTab(registersView, registersView->windowTitle(), registersIcon);
        }

        const auto [typeHierarchyView, typeHierarchyIcon] = getOrCreateView(QString(SuTypeHierarchyTypes::View));
        if (typeHierarchyView)
        {
            rightFolder->addTab(typeHierarchyView, typeHierarchyView->windowTitle(), typeHierarchyIcon);
        }

        if (variablesView)
        {
            const int index = rightFolder->indexOf(variablesView);
            if (index >= 0)
            {
                rightFolder->setCurrentIndex(index);
            }
        }
    }

    // Center column, bottom row: the Debug view shares it with the debug tool folder 1:1.
    // Problems and Search Results stay beside Debug; the tool folder holds the debuggee's Run
    // page, the Debugger Console and the Break Points table.
    const auto [debugView, debugIcon] = getOrCreateView(QString(SuDebugViewTypes::DebugView));
    if (auto* bottomFolder = getFolder(SuNamedFolders::Bottom))
    {
        if (debugView)
        {
            bottomFolder->addTab(debugView, debugView->windowTitle(), debugIcon);
        }

        const auto [problemsView, problemsIcon] = getOrCreateView(QString(SuProblemsTypes::Problems));
        if (problemsView)
        {
            bottomFolder->addTab(problemsView, problemsView->windowTitle(), problemsIcon);
        }

        const auto [searchView, searchIcon] = getOrCreateView(QString(SuSearchResultsTypes::SearchResults));
        if (searchView)
        {
            bottomFolder->addTab(searchView, searchView->windowTitle(), searchIcon);
        }

        // History is a bottom view in both perspectives; opening Repository History from the
        // Debug perspective retargets the same per-window view.
        const auto [historyView, historyIcon] = getOrCreateView(QString(SuVcsViewTypes::History));
        if (historyView)
        {
            bottomFolder->addTab(historyView, historyView->windowTitle(), historyIcon);
        }

        if (debugView)
        {
            const int index = bottomFolder->indexOf(debugView);
            if (index >= 0)
            {
                bottomFolder->setCurrentIndex(index);
            }
        }

        if (auto* toolsFolder = createNamedFolder(SuNamedFolders::BottomRight, bottomFolder, qcw::RightDockArea))
        {
            const auto [breakpointsView, breakpointsIcon] = getOrCreateView(QString(SuDebugViewTypes::Breakpoints));
            if (breakpointsView)
            {
                toolsFolder->addTab(breakpointsView, breakpointsView->windowTitle(), breakpointsIcon);
            }

            const auto [debugConsole, debugConsoleIcon] = getOrCreateView(QString(SuDebugViewTypes::DebuggerConsole));
            if (debugConsole)
            {
                toolsFolder->addTab(debugConsole, debugConsole->windowTitle(), debugConsoleIcon);
            }

            const auto [runView, runIcon] = getOrCreateView(QString(SuRunViewTypes::RunConsoleHost));
            if (runView)
            {
                toolsFolder->addTab(runView, runView->windowTitle(), runIcon);
            }

            const auto [processesView, processesIcon] = getOrCreateView(QString(SuProcessViewTypes::Processes));
            if (processesView)
            {
                toolsFolder->addTab(processesView, processesView->windowTitle(), processesIcon);
            }

            const auto [buildConsole, buildConsoleIcon] = getOrCreateView(QString(SuConsoleTypes::BuildConsole));
            if (buildConsole)
            {
                toolsFolder->addTab(buildConsole, buildConsole->windowTitle(), buildConsoleIcon);
            }

            // Adding a tab makes it current, so the default tab is chosen after every view is
            // in the folder. Break Points is the current tab in the debug perspective.
            if (breakpointsView)
            {
                const int index = toolsFolder->indexOf(breakpointsView);
                if (index >= 0)
                {
                    toolsFolder->setCurrentIndex(index);
                }
            }
        }
    }

    // The splitter sizes are applied once the perspective is on screen: a container that is not
    // current yet has no width, and QSplitter would clamp every size to the minimum.
    QTimer::singleShot(0, this, [this]()
    {
        applyInitialSizes();
    });
}

void SuPythonDebugPerspective::applyInitialSizes()
{
    auto* container = folderContainer();
    if (!container || !window() || window()->width() <= 0 || window()->height() <= 0)
    {
        return;
    }

    const int width = window()->width();
    const int leftWidth = 360;
    const int rightWidth = 360;

    // Use each splitter's own extent rather than the window's: the tab bar and the window frame
    // make the two differ, and the requested ratio is the splitter's, not the window's.
    const auto sizeTwoToOne = [](QSplitter* splitter)
    {
        if (!splitter)
        {
            return;
        }
        const int total = splitter->orientation() == Qt::Vertical ? splitter->height() : splitter->width();
        if (total <= 0)
        {
            return;
        }
        const int first = total * 2 / 3;
        splitter->setSizes({ first, total - first });
    };

    if (auto* leftFolder = getFolder(SuNamedFolders::Left))
    {
        sizeTwoToOne(container->parentSplitter(leftFolder));
    }

    // The bottom row is a horizontal splitter holding Debug and the tool folder (1:1); its
    // parent is the vertical center splitter (editors above, bottom row below, 2:1).
    if (auto* bottomFolder = getFolder(SuNamedFolders::Bottom))
    {
        if (auto* bottomRow = container->parentSplitter(bottomFolder))
        {
            if (bottomRow->orientation() == Qt::Horizontal && bottomRow->width() > 0)
            {
                const int first = bottomRow->width() / 2;
                bottomRow->setSizes({ first, bottomRow->width() - first });
                sizeTwoToOne(container->parentSplitter(bottomRow));
            }
        }
    }

    // Prefer 360 px for the two side columns; the center keeps the remaining width.
    if (auto* leftFolder = getFolder(SuNamedFolders::Left))
    {
        leftFolder->setMinimumWidth(leftWidth);
    }

    if (auto* rightFolder = getFolder(SuNamedFolders::Right))
    {
        rightFolder->setMinimumWidth(rightWidth);
        // The tab bar may have measured its tabs while the column was narrower and left the
        // second tab in the overflow list. Switching once after the width settled makes it
        // re-evaluate.
        if (rightFolder->count() > 1)
        {
            const int current = rightFolder->currentIndex();
            rightFolder->setCurrentIndex((current + 1) % rightFolder->count());
            rightFolder->setCurrentIndex(current);
        }
    }
}

QT_END_NAMESPACE
