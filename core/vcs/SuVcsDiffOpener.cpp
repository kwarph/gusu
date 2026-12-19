// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuVcsDiffOpener.h"

#include "SuIconNames.h"
#include "SuIcons.h"
#include <QCoreApplication>
#include <QDir>
#include <QcwNotification.h>
#include <QcwNotificationManager.h>
#include <QcwPluginManager.h>
#include <QcwTabFolder.h>
#include <QcwViewCreator.h>
#include <QcwWindow.h>

QT_BEGIN_NAMESPACE

namespace
{
QString translate(const char* text)
{
    return QCoreApplication::translate("SuVcsDiffOpener", text);
}

void postWarning(const QString& text)
{
    QcwNotification notification;
    notification.level = QcwNotification::Level::Warning;
    notification.title = translate("Diff");
    notification.text = text;
    QcwNotificationManager::instance()->post(notification);
}

QString cleanedPath(const QString& path)
{
    return path.isEmpty() ? QString {} : QDir::cleanPath(path);
}
} // namespace

SuVcsDiffView* SuVcsDiffOpener::open(QcwWindow* window,
                                     QcwPluginManager* plugins,
                                     const QString& diffViewType,
                                     const QString& repositoryRoot,
                                     const SuVcsDiffView::Side& left,
                                     const SuVcsDiffView::Side& right)
{
    const bool leftValid = !left.path.isEmpty() || left.revision == SuVcsRevision::Empty;
    const bool rightValid = !right.path.isEmpty() || right.revision == SuVcsRevision::Empty;
    if (!window || !plugins || diffViewType.isEmpty() || repositoryRoot.isEmpty() || !leftValid || !rightValid)
    {
        return nullptr;
    }

    QcwTabFolder* folder = window->sharedFolder();
    if (!folder)
    {
        postWarning(translate("The window has no editor area for the diff."));
        return nullptr;
    }

    const QString root = cleanedPath(repositoryRoot);
    for (QcwView* existing : window->allViews())
    {
        auto* diff = qobject_cast<SuVcsDiffView*>(existing);
        if (!diff)
        {
            continue;
        }
        if (cleanedPath(diff->repositoryRoot()) == root &&
            cleanedPath(diff->leftSide().path) == cleanedPath(left.path) &&
            cleanedPath(diff->rightSide().path) == cleanedPath(right.path) &&
            diff->leftSide().revision == left.revision && diff->rightSide().revision == right.revision &&
            diff->leftSide().revisionId == left.revisionId && diff->rightSide().revisionId == right.revisionId)
        {
            const int index = folder->indexOf(diff);
            if (index >= 0)
            {
                folder->setCurrentIndex(index);
            }
            window->revealView(diff);
            return diff;
        }
    }

    auto* creator = plugins->getPluginT<QcwViewCreator>(diffViewType);
    if (!creator)
    {
        postWarning(translate("The VCS diff view is not available."));
        return nullptr;
    }

    const QList<QVariant> args { root,
                                 cleanedPath(left.path),
                                 int(left.revision),
                                 cleanedPath(right.path),
                                 int(right.revision),
                                 left.revisionId,
                                 right.revisionId };
    auto* diff = qobject_cast<SuVcsDiffView*>(creator->create(nullptr, true, args));
    if (!diff)
    {
        postWarning(translate("The diff view could not be created."));
        return nullptr;
    }

    const QString title = QcwWindow::makeNewViewName(window, diff->suggestedTitle());
    diff->setWindowTitle(title);
    const int index = folder->addTab(diff, title, SuIcons::icon(SuIconNames::Diff));
    folder->setCurrentIndex(index);
    window->revealView(diff);
    return diff;
}

QT_END_NAMESPACE
