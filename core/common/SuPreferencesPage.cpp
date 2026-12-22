// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuPreferencesPage.h"

QT_BEGIN_NAMESPACE

SuPreferencesPage::SuPreferencesPage(QWidget* parent) :
    QcwPreferencesPage { parent }
{
}

void SuPreferencesPage::changeEvent(QEvent* event)
{
    if (event->type() == QEvent::LanguageChange)
    {
        retranslateUi();
    }
    QcwPreferencesPage::changeEvent(event);
}

void SuPreferencesPage::retranslateUi()
{
}

QT_END_NAMESPACE
