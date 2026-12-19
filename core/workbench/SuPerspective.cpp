// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuPerspective.h"
#include "QcwTabFolder.h"
#include "SuNamedFolders.h"

#include <QcwView.h>
#include <QcwTabFolderContainer.h>
#include <QcwWindow.h>

#include <QSet>
#include <QSplitter>

QT_BEGIN_NAMESPACE

SuPerspective::SuPerspective(QcwWindow* window) :
    QcwPerspective { window }
{
}

void SuPerspective::createInitialLayout()
{
    auto* container = folderContainer();
    if (!container)
    {
        return;
    }

    auto centralFolder = window()->sharedFolder();
    if (centralFolder)
    {
        container->addSharedFolder(centralFolder, nullptr, qcw::LeftDockArea);
    }
    else
    {
        centralFolder = container->createFolder(nullptr, qcw::LeftDockArea);
    }

    container->setCentralFolder(centralFolder);
    mNamedFolders.insert(SuNamedFolders::Central, centralFolder);

    auto leftFolder = container->createFolder(centralFolder, qcw::LeftDockArea);
    container->setEmptyFolderAction(leftFolder, qcw::EmptyFolderAction::Hide);
    mNamedFolders.insert(SuNamedFolders::Left, leftFolder);

    QcwTabFolder* rightFolder { nullptr };
    QcwTabFolder* bottomFolder { nullptr };

    const int viewSize = 260;
    if (isRightLeftSameHeight())
    {
        rightFolder = container->createFolder(centralFolder, qcw::RightDockArea);
        bottomFolder = container->createFolder(centralFolder, qcw::BottomDockArea);

        // Set initial size for each folder
        if (auto* splitter = container->parentSplitter(leftFolder))
        {
            splitter->setSizes({ viewSize, window()->width() - viewSize * 2, viewSize });
        }
    }
    else
    {
        bottomFolder = container->createFolder(centralFolder, qcw::BottomDockArea);
        rightFolder = container->createFolder(centralFolder, qcw::RightDockArea);

        // Set initial size for each folder
        if (auto* splitter = container->parentSplitter(leftFolder))
        {
            splitter->setSizes({ viewSize, window()->width() - viewSize });
        }

        if (auto* splitter = container->parentSplitter(rightFolder))
        {
            splitter->setSizes({ window()->width() - viewSize * 2, viewSize });
        }
    }

    if (auto* splitter = container->parentSplitter(bottomFolder))
    {
        splitter->setSizes({ window()->height() - viewSize, viewSize });
    }

    container->setEmptyFolderAction(rightFolder, qcw::EmptyFolderAction::Hide);
    mNamedFolders.insert(SuNamedFolders::Right, rightFolder);

    container->setEmptyFolderAction(bottomFolder, qcw::EmptyFolderAction::Hide);
    mNamedFolders.insert(SuNamedFolders::Bottom, bottomFolder);
}

QcwTabFolder* SuPerspective::createNamedFolder(const QLatin1String& name,
                                               QcwTabFolder* reference,
                                               qcw::DockArea area)
{
    auto* container = folderContainer();
    if (!container)
    {
        return nullptr;
    }

    QcwTabFolder* folder = container->createFolder(reference, area);
    if (!folder)
    {
        return nullptr;
    }

    container->setEmptyFolderAction(folder, qcw::EmptyFolderAction::Hide);
    mNamedFolders.insert(name, folder);
    return folder;
}

QcwTabFolder* SuPerspective::folderOfViewType(QLatin1String viewType) const
{
    const QString type = QString { viewType };
    QSet<QcwView*> views;
    collectViews(views);

    for (QcwView* view : views)
    {
        if (!view || view->type() != type)
        {
            continue;
        }

        for (QWidget* widget = view->parentWidget(); widget; widget = widget->parentWidget())
        {
            if (auto* folder = qobject_cast<QcwTabFolder*>(widget))
            {
                return folder;
            }
        }
    }

    return nullptr;
}

QcwView* SuPerspective::ensureViewInFolder(const QString& viewType, QLatin1String nearViewType)
{
    if (QcwView* existing = window()->viewOfType(viewType))
    {
        return existing;
    }

    QcwTabFolder* folder = folderOfViewType(nearViewType);
    if (!folder)
    {
        return nullptr;
    }

    const auto [view, icon] = getOrCreateView(viewType);
    if (!view)
    {
        return nullptr;
    }
    folder->addTab(view, view->windowTitle(), icon);
    return view;
}

QT_END_NAMESPACE
