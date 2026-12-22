// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"

#include <QcwPreferencesPage.h>
#include <QEvent>

QT_BEGIN_NAMESPACE

/**
 * @class SuPreferencesPage
 * @brief A QcwPreferencesPage that routes QEvent::LanguageChange to retranslateUi().
 *
 * @details QcwPreferencesPage itself has no language-change hook, so every page that wants
 * to follow a live language switch has to handle the event. This base keeps that routing in
 * one place: a subclass stores the widgets it created and re-applies its text in
 * retranslateUi(). The page's name() is already re-queried by QcwPreferencesWidget, so only
 * the page content belongs in the override.
 */
class GUSU_EXPORT SuPreferencesPage : public QcwPreferencesPage
{
    Q_OBJECT
public:
    explicit SuPreferencesPage(QWidget* parent = nullptr);

protected:
    void changeEvent(QEvent* event) override;

    /**
     * @brief Re-applies the page's own text after the UI language changed.
     * @details The default does nothing. Resolve every text with tr() again instead of
     *          caching a QString translated in the constructor, and leave the current setting
     *          values and the controls' state untouched.
     */
    virtual void retranslateUi();
};

QT_END_NAMESPACE
