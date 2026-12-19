// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"

#include <QWidget>

QT_BEGIN_NAMESPACE

class QAction;
class QMenu;
class QToolButton;

/**
 * @class SuSplitToolButton
 * @brief A toolbar action with a separate menu button, composed of two plain tool buttons.
 *
 * @details A `QToolButton` with `MenuButtonPopup` divides its width between the action icon
 * and the menu arrow *inside one style box*. Under a theme stylesheet
 * (`QToolBar QToolButton { width: 19px; }`) `QStyleSheetStyle` sizes that box from the icon
 * only — `PM_MenuButtonIndicator` reports 0 — so the arrow and the icon are squeezed into the
 * same 19 px, and widening the button makes the style centre the icon over the whole width,
 * leaving a hole on the left. Tuning a width per button is fragile and theme-dependent.
 *
 * This widget avoids that layout entirely: two ordinary `QToolButton`s sit next to each other
 * in a zero-spacing layout, so the action icon and the chevron each get their own standard
 * theme box. Any theme and any style sizes them like every other toolbar button; split
 * buttons use this class.
 *
 * The action button follows the action's enabled state; the menu button stays usable so the
 * history list is reachable even when the step is at the end of the chain. The menu button
 * hides the style's own popup indicator, because the 10 px triangle icon is the arrow: without
 * that, `InstantPopup` would draw a second, filled triangle next to it.
 *
 * @see SuToolBar
 */
class GUSU_EXPORT SuSplitToolButton : public QWidget
{
    Q_OBJECT
public:
    explicit SuSplitToolButton(QWidget* parent = nullptr);

    /// Binds the action to the left button and the menu to the arrow button.
    void setAction(QAction* action, QMenu* menu);

    QToolButton* actionButton() const;
    QToolButton* menuButton() const;

    /// The filled triangle next to the action icon, in logical pixels.
    static constexpr int MenuIconSize = 10;

private:
    QToolButton* mActionButton { nullptr };
    QToolButton* mMenuButton { nullptr };
};

QT_END_NAMESPACE
