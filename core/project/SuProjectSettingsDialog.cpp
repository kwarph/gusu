// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuProjectSettingsDialog.h"

#include "SuProject.h"
#include "SuProjectPreferences.h"

#include <QcwPreferencesPage.h>
#include <QcwSettingsProvider.h>

#include <QDialogButtonBox>
#include <QLabel>
#include <QSettings>
#include <QTabWidget>
#include <QVBoxLayout>

QT_BEGIN_NAMESPACE

SuProjectSettingsDialog::SuProjectSettingsDialog(const QString& title,
                                                 SuProject* project,
                                                 const QString& groupPrefix,
                                                 QWidget* parent) :
    QDialog { parent }
{
    setObjectName(QStringLiteral("projectSettingsDialog"));
    setWindowTitle(title);
    resize(820, 560);

    auto* layout = new QVBoxLayout { this };
    auto* tabs = new QTabWidget { this };
    tabs->setObjectName(QStringLiteral("projectSettingsTabs"));
    layout->addWidget(tabs, 1);

    const QString settingsPath = project ? project->settingsFilePath() : QString();
    const QcwSettingsProvider provider = [settingsPath]()
    {
        return QSettings { settingsPath, QSettings::IniFormat };
    };

    const QMap<QString, QcwPreferencesPage*> pages = SuProjectPreferences::createPages(project, this);
    for (auto it = pages.cbegin(); it != pages.cend(); ++it)
    {
        QcwPreferencesPage* page = it.value();
        if (!page)
        {
            continue;
        }
        if (!it.key().startsWith(groupPrefix))
        {
            delete page;
            continue;
        }
        // Project pages read the provider only from loadSettings(), which the Preferences
        // widget calls when a page becomes visible; here the dialog is that widget.
        page->setSettingsProvider(provider);
        page->loadSettings();
        tabs->addTab(page, page->name());
    }

    // ... including on every later switch: a page can show a value another page just wrote.
    // The Steps page's System command preview is derived from the build options the CMake page
    // edits (its tool chain), and loading it only once left the old command on screen until the
    // configuration selector was touched (IDE-014). Connected after the loop, so the initial
    // load above is the only one the first tab gets.
    connect(tabs, &QTabWidget::currentChanged, this, [tabs](int index)
    {
        auto* page = qobject_cast<QcwPreferencesPage*>(tabs->widget(index));
        if (page)
        {
            page->loadSettings();
        }
    });

    if (tabs->count() == 0)
    {
        auto* empty = new QLabel { tr("This project has no settings page for this dialog."), this };
        empty->setWordWrap(true);
        tabs->addTab(empty, tr("Settings"));
    }

    auto* buttons = new QDialogButtonBox { QDialogButtonBox::Close, this };
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);
}

QT_END_NAMESPACE
