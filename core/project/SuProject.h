// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"
#include <QcwSettingsProvider.h>

#include <QString>
#include <QVariant>

QT_BEGIN_NAMESPACE

class SuProjectPrivate;

struct SuProjectContext
{
    QString name;
    QString location;
    QString settingsFile;
    QString fallbackSettingsDirectory;
};

/**
 * @class SuProject
 * @brief One project of the open workspace.
 *
 * @details A SuProject is a plain data/session object: type, name, absolute location, the
 * settings file it uses and the opened flag. It is created only by SuProjectCreator; there is
 * no public constructor and no invalid state. All name, path, permission, nesting and settings
 * checks live in the creator, so a non-null SuProject is ready to use.
 *
 * Settings are local state and are never copied into the workbench INI; readers combine them
 * with the global settings as overrides.
 */
class GUSU_EXPORT SuProject
{
public:
    ~SuProject();

    SuProject(const SuProject&) = delete;
    SuProject& operator=(const SuProject&) = delete;

    /// The stable project type id, set by the creator.
    QString type() const;

    QcwSettingsProvider settingsProvider() const;

    QString name() const;
    QString location() const;
    bool isOpened() const;

    /// The absolute path of the settings file this project uses.
    QString settingsFilePath() const;

    /// Whether the project file carries an explicit override for @p key.
    bool hasSettingValue(const QString& key) const;

    /// The project override, or @p fallback when the key is absent.
    QVariant settingValue(const QString& key, const QVariant& fallback = {}) const;

    /// Writes one override; false when the project settings file is not writable.
    bool setSettingValue(const QString& key, const QVariant& value);

    /// Removes one override; false when the project settings file is not writable.
    bool removeSettingValue(const QString& key);

private:
    SuProject(const SuProjectContext& context, const QString& type, bool newlyCreated);

    // functions for SuProjectCreator
    bool shouldCleanupOnDiscard() const;

    // functions for SuProjectManager
    void setOpened(bool opened);
    void relocate(const QString& newName, const QString& newLocation, const QString& settingsFile);

private:
    SuProjectPrivate* impl;

    friend class SuProjectCreator;
    friend class SuProjectManager;
};

QT_END_NAMESPACE
