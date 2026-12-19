// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuProject.h"

#include <QSettings>

QT_BEGIN_NAMESPACE

class SuProjectPrivate
{
public:
    SuProjectPrivate(const SuProjectContext& context, const QString& projectType, bool newlyCreated) :
        type { projectType },
        name { context.name },
        location { context.location },
        settingsFile { context.settingsFile },
        newlyCreated { newlyCreated }
    {
    }

public:
    QString type;
    QString name;
    QString location;
    QString settingsFile;
    bool opened { true };
    bool newlyCreated { false };
};

// -----------------------------------------------------------------------------

SuProject::SuProject(const SuProjectContext& context, const QString& type, bool newlyCreated) :
    impl { new SuProjectPrivate { context, type, newlyCreated } }
{
}

SuProject::~SuProject()
{
    delete impl;
}

QString SuProject::type() const
{
    return impl->type;
}

QcwSettingsProvider SuProject::settingsProvider() const
{
    const QString path = impl->settingsFile;
    Q_ASSERT(!path.isEmpty());
    return [path]()
    {
        return QSettings { path, QSettings::IniFormat };
    };
}

QString SuProject::name() const
{
    return impl->name;
}

QString SuProject::location() const
{
    return impl->location;
}

bool SuProject::isOpened() const
{
    return impl->opened;
}

QString SuProject::settingsFilePath() const
{
    return impl->settingsFile;
}

bool SuProject::hasSettingValue(const QString& key) const
{
    Q_ASSERT(!impl->settingsFile.isEmpty());
    QSettings settings { impl->settingsFile, QSettings::IniFormat };
    return settings.contains(key);
}

QVariant SuProject::settingValue(const QString& key, const QVariant& fallback) const
{
    Q_ASSERT(!impl->settingsFile.isEmpty());
    QSettings settings { impl->settingsFile, QSettings::IniFormat };
    return settings.value(key, fallback);
}

bool SuProject::setSettingValue(const QString& key, const QVariant& value)
{
    Q_ASSERT(!impl->settingsFile.isEmpty());
    QSettings settings { impl->settingsFile, QSettings::IniFormat };
    settings.setValue(key, value);
    settings.sync();
    return settings.status() == QSettings::NoError;
}

bool SuProject::removeSettingValue(const QString& key)
{
    Q_ASSERT(!impl->settingsFile.isEmpty());
    QSettings settings { impl->settingsFile, QSettings::IniFormat };
    settings.remove(key);
    settings.sync();
    return settings.status() == QSettings::NoError;
}

bool SuProject::shouldCleanupOnDiscard() const
{
    return impl->newlyCreated;
}

void SuProject::setOpened(bool opened)
{
    impl->opened = opened;
}

void SuProject::relocate(const QString& newName, const QString& newLocation, const QString& settingsFile)
{
    impl->name = newName;
    impl->location = newLocation;
    impl->settingsFile = settingsFile;
}

QT_END_NAMESPACE
