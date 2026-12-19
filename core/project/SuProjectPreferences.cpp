// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuProjectPreferences.h"

#include "SuProject.h"

#include <QcwPreferencesDialog.h>
#include <QcwPreferencesPage.h>

#include <QCoreApplication>
#include <QHash>
#include <QPointer>
#include <QSettings>

QT_BEGIN_NAMESPACE

namespace
{
QMap<QString, SuProjectPreferences::PageFactory>& factories()
{
    static QMap<QString, SuProjectPreferences::PageFactory> registry;
    return registry;
}

QHash<QString, QPointer<QcwPreferencesDialog>>& openDialogs()
{
    static QHash<QString, QPointer<QcwPreferencesDialog>> dialogs;
    return dialogs;
}
} // namespace

void SuProjectPreferences::registerPage(const QString& group, PageFactory factory)
{
    if (group.isEmpty() || !factory)
    {
        return;
    }

    factories().insert(group, std::move(factory));
}

bool SuProjectPreferences::hasPages()
{
    return !factories().isEmpty();
}

QMap<QString, QcwPreferencesPage*> SuProjectPreferences::createPages(SuProject* project, QWidget* parent)
{
    QMap<QString, QcwPreferencesPage*> pages;
    if (!project)
    {
        return pages;
    }

    for (auto factory = factories().cbegin(); factory != factories().cend(); ++factory)
    {
        if (QcwPreferencesPage* page = factory.value()(project, parent))
        {
            pages.insert(factory.key(), page);
        }
    }
    return pages;
}

void SuProjectPreferences::showFor(SuProject* project, QWidget* parent)
{
    if (!project || !hasPages())
    {
        return;
    }

    if (QcwPreferencesDialog* existing = openDialogs().value(project->name()))
    {
        existing->raise();
        existing->activateWindow();
        return;
    }

    // Capture the path, not the project: the page store stays valid even if the project is
    // removed while the dialog is open.
    const QString settingsPath = project->settingsFilePath();
    const QcwSettingsProvider provider = [settingsPath]()
    {
        return QSettings { settingsPath, QSettings::IniFormat };
    };

    const QMap<QString, QcwPreferencesPage*> pages = createPages(project);
    if (pages.isEmpty())
    {
        return;
    }

    auto* dialog = new QcwPreferencesDialog { pages, provider, parent };
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setWindowTitle(
        QCoreApplication::translate("SuProjectPreferences", "Project Properties — %1").arg(project->name()));

    // The dialog borrows the pages, so the registry owns their lifetime. The widget detaches
    // the visible page before the dialog's children go away, which makes deleting them from
    // the destroyed handler safe.
    const QString projectName = project->name();
    QObject::connect(dialog, &QObject::destroyed, dialog, [pages, projectName]()
    {
        qDeleteAll(pages);
        openDialogs().remove(projectName);
    });

    openDialogs().insert(projectName, dialog);
    dialog->show();
}

QT_END_NAMESPACE
