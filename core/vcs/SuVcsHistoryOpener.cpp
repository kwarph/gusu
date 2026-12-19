// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuVcsHistoryOpener.h"

#include "SuIconNames.h"
#include "SuIcons.h"
#include "SuVcsHistoryTarget.h"

#include <QCoreApplication>
#include <QDir>
#include <QcwNotification.h>
#include <QcwNotificationManager.h>
#include <QcwPluginManager.h>
#include <QcwTabFolder.h>
#include <QcwView.h>
#include <QcwViewCreator.h>
#include <QcwWindow.h>

QT_BEGIN_NAMESPACE

namespace
{
QString translate(const char* text)
{
    return QCoreApplication::translate("SuVcsHistoryOpener", text);
}

void postWarning(const QString& text)
{
    QcwNotification notification;
    notification.level = QcwNotification::Level::Warning;
    notification.title = translate("History");
    notification.text = text;
    QcwNotificationManager::instance()->post(notification);
}

QString cleanedPath(const QString& path)
{
    return path.isEmpty() ? QString {} : QDir::cleanPath(path);
}
} // namespace

SuVcsHistoryTarget* SuVcsHistoryOpener::open(QcwWindow* window,
                                             QcwPluginManager* plugins,
                                             const QString& historyViewType,
                                             const QString& repositoryRoot,
                                             const QString& absolutePath)
{
    if (!window || historyViewType.isEmpty() || repositoryRoot.isEmpty())
    {
        return nullptr;
    }

    const QString root = cleanedPath(repositoryRoot);
    const QString path = cleanedPath(absolutePath);

    if (QcwView* existingView = window->viewOfType(historyViewType))
    {
        if (auto* existing = qobject_cast<SuVcsHistoryTarget*>(existingView))
        {
            existing->setTarget(root, path);
            window->revealView(existingView);
            return existing;
        }
    }

    if (!plugins)
    {
        return nullptr;
    }
    auto* creator = plugins->getPluginT<QcwViewCreator>(historyViewType);
    if (!creator)
    {
        postWarning(translate("The VCS history view is not available."));
        return nullptr;
    }

    QcwView* view = creator->create(nullptr, true, { root, path });
    auto* target = qobject_cast<SuVcsHistoryTarget*>(view);
    if (!view || !target)
    {
        postWarning(translate("The history view could not be created."));
        if (view)
        {
            view->deleteLater();
        }
        return nullptr;
    }

    QcwTabFolder* folder = window->sharedFolder();
    if (!folder)
    {
        postWarning(translate("The window has no area for the history view."));
        view->deleteLater();
        return nullptr;
    }

    const QString title = QcwWindow::makeNewViewName(
        window, view->windowTitle().isEmpty() ? translate("History") : view->windowTitle());
    view->setWindowTitle(title);
    const int index = folder->addTab(view, title, SuIcons::icon(SuIconNames::History));
    folder->setCurrentIndex(index);
    window->revealView(view);
    return target;
}

SuVcsHistoryTarget* SuVcsHistoryOpener::openRepository(QcwWindow* window,
                                                       QcwPluginManager* plugins,
                                                       const QString& historyViewType,
                                                       const QString& repositoryRoot)
{
    return open(window, plugins, historyViewType, repositoryRoot, {});
}

SuVcsHistoryTarget* SuVcsHistoryOpener::openAtCommit(QcwWindow* window,
                                                     QcwPluginManager* plugins,
                                                     const QString& historyViewType,
                                                     const QString& repositoryRoot,
                                                     const QString& absolutePath,
                                                     const QString& commitId)
{
    SuVcsHistoryTarget* view = open(window, plugins, historyViewType, repositoryRoot, absolutePath);
    if (view)
    {
        view->revealCommit(commitId);
    }
    return view;
}

QT_END_NAMESPACE
