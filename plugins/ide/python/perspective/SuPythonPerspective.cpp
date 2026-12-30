// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuPythonPerspective.h"

#include "SuPythonViewTypes.h"
#include "SuConsoleTypes.h"
#include "SuOutlineTypes.h"
#include "SuProblemsTypes.h"
#include "SuProcessViewTypes.h"
#include "SuSearchResultsTypes.h"
#include "SuRunViewTypes.h"
#include "SuTypeHierarchyTypes.h"
#include "SuVcsViewTypes.h"
#include "SuNamedFolders.h"

#include <QcwTabFolder.h>
#include <QcwTabFolderContainer.h>
#include <QcwView.h>
#include <QcwWindow.h>

#include <QSplitter>
#include <QTimer>

QT_BEGIN_NAMESPACE

SuPythonPerspective::SuPythonPerspective(QcwWindow* window) :
    SuPerspective { window }
{
}

void SuPythonPerspective::createInitialLayout()
{
    SuPerspective::createInitialLayout();

    const auto [view, icon] = getOrCreateView(QString(SuPythonViewTypes::ProjectView));
    if (!view)
    {
        return;
    }

    if (auto* leftFolder = getFolder(SuNamedFolders::Left))
    {
        leftFolder->addTab(view, view->windowTitle(), icon);

        // The Executables pane is a separate view in its own splitter folder below the
        // ProjectView, not a second tab of the project folder.
        if (auto* executablesFolder = createNamedFolder(SuNamedFolders::LeftBottom, leftFolder, qcw::BottomDockArea))
        {
            const auto [executablesView, executablesIcon] = getOrCreateView(QString(SuRunViewTypes::Executables));
            if (executablesView)
            {
                executablesFolder->addTab(executablesView, executablesView->windowTitle(), executablesIcon);
            }
        }
    }

    const auto [outlineView, outlineIcon] = getOrCreateView(QString(SuOutlineTypes::Outline));
    if (outlineView)
    {
        if (auto* rightFolder = getFolder(SuNamedFolders::Right))
        {
            rightFolder->addTab(outlineView, outlineView->windowTitle(), outlineIcon);
        }
    }

    const auto [typeHierarchyView, typeHierarchyIcon] = getOrCreateView(QString(SuTypeHierarchyTypes::View));
    if (typeHierarchyView)
    {
        if (auto* rightFolder = getFolder(SuNamedFolders::Right))
        {
            rightFolder->addTab(typeHierarchyView, typeHierarchyView->windowTitle(), typeHierarchyIcon);
        }
    }

    const auto [problemsView, problemsIcon] = getOrCreateView(QString(SuProblemsTypes::Problems));
    if (problemsView)
    {
        if (auto* bottomFolder = getFolder(SuNamedFolders::Bottom))
        {
            bottomFolder->addTab(problemsView, problemsView->windowTitle(), problemsIcon);
        }
    }

    const auto [searchView, searchIcon] = getOrCreateView(QString(SuSearchResultsTypes::SearchResults));
    if (searchView)
    {
        if (auto* bottomFolder = getFolder(SuNamedFolders::Bottom))
        {
            bottomFolder->addTab(searchView, searchView->windowTitle(), searchIcon);
        }
    }

    const auto [changesView, changesIcon] = getOrCreateView(QString(SuVcsViewTypes::Changes));
    if (changesView)
    {
        if (auto* bottomFolder = getFolder(SuNamedFolders::Bottom))
        {
            bottomFolder->addTab(changesView, changesView->windowTitle(), changesIcon);
        }
    }

    // One History view per window, next to Changes. The Log command retargets it and reveals
    // it; it is created here so the view stays available (and remembers its title) like the
    // other bottom panels.
    const auto [historyView, historyIcon] = getOrCreateView(QString(SuVcsViewTypes::History));
    if (historyView)
    {
        if (auto* bottomFolder = getFolder(SuNamedFolders::Bottom))
        {
            bottomFolder->addTab(historyView, historyView->windowTitle(), historyIcon);
        }
    }

    const auto [consoleView, consoleIcon] = getOrCreateView(QString(SuConsoleTypes::BuildConsole));
    if (consoleView)
    {
        if (auto* bottomFolder = getFolder(SuNamedFolders::Bottom))
        {
            bottomFolder->addTab(consoleView, consoleView->windowTitle(), consoleIcon);
        }
    }

    const auto [vcsConsoleView, vcsConsoleIcon] = getOrCreateView(QString(SuVcsViewTypes::Console));
    if (vcsConsoleView)
    {
        if (auto* bottomFolder = getFolder(SuNamedFolders::Bottom))
        {
            bottomFolder->addTab(vcsConsoleView, vcsConsoleView->windowTitle(), vcsConsoleIcon);
        }
    }

    const auto [runView, runIcon] = getOrCreateView(QString(SuRunViewTypes::RunConsoleHost));
    if (runView)
    {
        if (auto* bottomFolder = getFolder(SuNamedFolders::Bottom))
        {
            bottomFolder->addTab(runView, runView->windowTitle(), runIcon);
        }
    }

    const auto [processesView, processesIcon] = getOrCreateView(QString(SuProcessViewTypes::Processes));
    if (processesView)
    {
        if (auto* bottomFolder = getFolder(SuNamedFolders::Bottom))
        {
            bottomFolder->addTab(processesView, processesView->windowTitle(), processesIcon);
        }
    }

    // Splitters cannot be sized before the perspective is on screen: a hidden container has no
    // extent and QSplitter would clamp every requested size to the minimum.
    QTimer::singleShot(0, this, [this]()
    {
        applyInitialSizes();
    });
}

void SuPythonPerspective::applyInitialSizes()
{
    auto* container = folderContainer();
    if (!container || !window() || window()->width() <= 0 || window()->height() <= 0)
    {
        return;
    }

    constexpr int SideWidth = 360;
    constexpr int BottomHeight = 300;

    // Left column: ProjectView above Executables, 2:1. The folder minimum keeps the column at
    // 360 px; QcwTabFolder only raises that minimum from the tab bar and never lowers a host's.
    if (auto* leftFolder = getFolder(SuNamedFolders::Left))
    {
        auto* leftColumn = container->parentSplitter(leftFolder);
        if (leftColumn)
        {
            const int total = leftColumn->height();
            if (total > 0)
            {
                const int first = total * 2 / 3;
                leftColumn->setSizes({ first, total - first });
            }
        }
        leftFolder->setMinimumWidth(SideWidth);
    }

    // Right column (Outline): 360 px; the editor area keeps the rest of the splitter.
    if (auto* rightFolder = getFolder(SuNamedFolders::Right))
    {
        if (auto* rightSplitter = container->parentSplitter(rightFolder))
        {
            const int total = rightSplitter->width();
            if (rightSplitter->orientation() == Qt::Horizontal && total > 0)
            {
                const int right = qMin(SideWidth, total);
                rightSplitter->setSizes({ total - right, right });
            }
        }
        rightFolder->setMinimumWidth(SideWidth);
    }

    // Bottom row (Problems / Search Results / Changes / Build / Run): 300 px high. Its splitter
    // is the vertical center splitter with the editor row above and the bottom row below.
    if (auto* bottomFolder = getFolder(SuNamedFolders::Bottom))
    {
        if (auto* bottomSplitter = container->parentSplitter(bottomFolder))
        {
            const int total = bottomSplitter->height();
            if (bottomSplitter->orientation() == Qt::Vertical && total > 0)
            {
                const int bottom = qMin(BottomHeight, total);
                bottomSplitter->setSizes({ total - bottom, bottom });
            }
        }
    }
}

QT_END_NAMESPACE
