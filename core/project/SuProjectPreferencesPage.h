// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"
#include <QcwPreferencesPage.h>

QT_BEGIN_NAMESPACE

class SuProject;

class GUSU_EXPORT SuProjectPreferencesPage : public QcwPreferencesPage
{
    Q_OBJECT
public:
    //  project parameter:
    //  1. Access the global QSettings when the project is nullptr, otherwise only access the QSettings of the project;
    //  2. Different scopes display different content.
    explicit SuProjectPreferencesPage(SuProject* project = nullptr, QWidget* parent = nullptr);

protected:
    SuProject* project() const
    {
        return mProject;
    }

private:
    SuProject* mProject { nullptr };
};

QT_END_NAMESPACE
