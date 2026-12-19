// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuFindInFilesServiceImpl.h"

#include "SuEditor.h"
#include "SuEditorService.h"
#include "SuFindInFilesDialog.h"
#include "SuProject.h"
#include "SuProjectManager.h"
#include "SuSearchWindow.h"
#include "SuServices.h"

#include <QcwNotification.h>
#include <QcwNotificationManager.h>
#include <QcwWindow.h>

#include <QCoreApplication>

QT_BEGIN_NAMESPACE

namespace
{
QString translate(const char* text)
{
    return QCoreApplication::translate("SuFindInFilesServiceImpl", text);
}

void postWarning(const QString& text)
{
    QcwNotification notification;
    notification.level = QcwNotification::Level::Warning;
    notification.title = translate("Find in Files");
    notification.text = text;
    notificationManager->post(notification);
}

bool hasSearchScope()
{
    for (SuProject* project : projectManager->allProjects())
    {
        if (project && project->isOpened())
        {
            return true;
        }
    }

    if (auto* editors = SuServices::get<SuEditorService>())
    {
        for (SuEditor* editor : editors->openEditors())
        {
            if (editor && !editor->filePath().isEmpty())
            {
                return true;
            }
        }
    }
    return false;
}
} // namespace

QString SuFindInFilesServiceImpl::serviceName() const
{
    return QStringLiteral("FindInFiles");
}

void SuFindInFilesServiceImpl::showFindInFilesDialog(QWidget* origin)
{
    QcwWindow* window = searchWindowForOrigin(origin);
    if (!window)
    {
        qWarning() << "SuFindInFilesService: the origin widget belongs to no window";
        return;
    }

    if (!hasSearchScope())
    {
        postWarning(translate("Open a project or an editor to search."));
        return;
    }

    if (auto* existing = window->findChild<SuFindInFilesDialog*>())
    {
        existing->seedQueryFromCurrentEditor();
        existing->show();
        existing->raise();
        existing->activateWindow();
        return;
    }

    auto* dialog = new SuFindInFilesDialog { window };
    dialog->seedQueryFromCurrentEditor();
    dialog->show();
    dialog->raise();
    dialog->activateWindow();
}

QT_END_NAMESPACE
