// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"

#include <QIcon>
#include <QLatin1String>
#include <QString>

QT_BEGIN_NAMESPACE

/**
 * @struct SuOutlineFilterItem
 * @brief One toggleable Outline filter: a symbol kind family the user can show or hide.
 *
 * @details A language model supplies the items its editor's symbols fall into (classes,
 * functions, ...), each with the settingKey that persists its check state. The filter dialog
 * shows them; the enabled state itself is not part of the item, so every model of the same
 * language reads the same value from the settings store.
 *
 * @c settingKey is the complete QSettings key, by convention
 * <tt>gusu/&lt;language&gt;/outline/&lt;name&gt;</tt> — for example
 * <tt>gusu/cpp/outline/functions</tt>. The rows tie themselves to an item by storing this key in
 * SuOutlineRoles::FilterKeyRole.
 */
struct SuOutlineFilterItem
{
    QIcon icon;
    QString name;
    QLatin1String settingKey;
};

/**
 * @struct SuOutlineFilterKeys
 * @brief The application topic an Outline filter change is published on.
 *
 * @details Every SuOutlineProxyModel subscribes to it and reloads its enabled filters, so a
 * check box toggled in one window also hides the rows in another window's Outline. The topic is
 * an announcement; its payload is empty and consumers re-read the settings store.
 */
struct SuOutlineFilterKeys
{
    static constexpr QLatin1String ChangedTopic { "app/gusu/outline/filtersChanged" };
};

/// The stored state of @p settingKey; true when the key was never written, which is the
/// "everything shown" default.
GUSU_EXPORT bool isOutlineFilterEnabled(const QString& settingKey);

/// Stores @p enabled under @p settingKey; the caller publishes SuOutlineFilterKeys::ChangedTopic.
GUSU_EXPORT void setOutlineFilterEnabled(const QString& settingKey, bool enabled);

QT_END_NAMESPACE
