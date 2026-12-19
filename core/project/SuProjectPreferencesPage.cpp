// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuProjectPreferencesPage.h"

QT_BEGIN_NAMESPACE

SuProjectPreferencesPage::SuProjectPreferencesPage(SuProject* project, QWidget* parent) :
    QcwPreferencesPage { parent }, mProject { project }
{
}

QT_END_NAMESPACE
