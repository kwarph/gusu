// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"

#include <QcwPlugin.h>

QT_BEGIN_NAMESPACE

class SuWindow;

class GUSU_EXPORT SuWindowCreator : public QcwPlugin
{
public:
    /// The category these plugins are registered under, used to list the available ones.
    static constexpr QLatin1String Category { "Window" };

    /// @brief The category this creator's plugins belong to.
    QString category() const override
    {
        return Category;
    }

    virtual SuWindow* create() = 0;
};

#define SuWindowCreator_iid "org.gusu.SuWindowCreator"

Q_DECLARE_INTERFACE(SuWindowCreator, SuWindowCreator_iid)

QT_END_NAMESPACE
