// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuBreakpointManager.h"

#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSettings>
#include <QUuid>

#include <QcwSettings.h>

QT_BEGIN_NAMESPACE

namespace
{
QString newId()
{
    return QUuid::createUuid().toString(QUuid::WithoutBraces);
}

QJsonObject toJson(const SuBreakpoint& breakpoint)
{
    QJsonObject object;
    object.insert(QStringLiteral("id"), breakpoint.id);
    object.insert(QStringLiteral("path"), breakpoint.path);
    object.insert(QStringLiteral("line"), breakpoint.line);
    if (!breakpoint.condition.isEmpty())
    {
        object.insert(QStringLiteral("condition"), breakpoint.condition);
    }
    if (!breakpoint.hitCondition.isEmpty())
    {
        object.insert(QStringLiteral("hitCondition"), breakpoint.hitCondition);
    }
    object.insert(QStringLiteral("enabled"), breakpoint.enabled);
    if (!breakpoint.anchorText.isEmpty())
    {
        object.insert(QStringLiteral("anchorText"), breakpoint.anchorText);
    }
    return object;
}
} // namespace

SuBreakpointManager::SuBreakpointManager(QObject* parent) :
    QObject { parent }
{
    load();
}

SuBreakpointManager::~SuBreakpointManager() = default;

QString SuBreakpointManager::normalizedPath(const QString& path)
{
    if (path.isEmpty())
    {
        return {};
    }
    return QDir::cleanPath(QFileInfo { path }.absoluteFilePath());
}

QString SuBreakpointManager::addBreakpoint(
    const QString& path, int line, const QString& condition, const QString& hitCondition, const QString& anchorText)
{
    const QString normalized = normalizedPath(path);
    if (normalized.isEmpty() || line <= 0)
    {
        return {};
    }
    const int existing = indexOfLine(normalized, line);
    if (existing >= 0)
    {
        return mBreakpoints.at(existing).id;
    }

    SuBreakpoint breakpoint;
    breakpoint.id = newId();
    breakpoint.path = normalized;
    breakpoint.line = line;
    breakpoint.condition = condition;
    breakpoint.hitCondition = hitCondition;
    breakpoint.enabled = true;
    breakpoint.anchorText = anchorText.trimmed();
    mBreakpoints.append(breakpoint);
    save();
    emit breakpointAdded(breakpoint);
    emit changed();
    return breakpoint.id;
}

bool SuBreakpointManager::removeBreakpoint(const QString& id)
{
    const int index = indexOfId(id);
    if (index < 0)
    {
        return false;
    }
    mBreakpoints.removeAt(index);
    save();
    emit breakpointRemoved(id);
    emit changed();
    return true;
}

bool SuBreakpointManager::setEnabled(const QString& id, bool enabled)
{
    const int index = indexOfId(id);
    if (index < 0)
    {
        return false;
    }
    if (mBreakpoints.at(index).enabled == enabled)
    {
        return true;
    }
    mBreakpoints[index].enabled = enabled;
    save();
    emit breakpointUpdated(mBreakpoints.at(index));
    emit changed();
    return true;
}

bool SuBreakpointManager::setConditions(const QString& id, const QString& condition, const QString& hitCondition)
{
    const int index = indexOfId(id);
    if (index < 0)
    {
        return false;
    }
    SuBreakpoint& breakpoint = mBreakpoints[index];
    if (breakpoint.condition == condition && breakpoint.hitCondition == hitCondition)
    {
        return true;
    }
    breakpoint.condition = condition;
    breakpoint.hitCondition = hitCondition;
    save();
    emit breakpointUpdated(breakpoint);
    emit changed();
    return true;
}

bool SuBreakpointManager::setLine(const QString& id, int line, const QString& anchorText)
{
    const int index = indexOfId(id);
    if (index < 0)
    {
        return false;
    }
    if (line <= 0)
    {
        return false;
    }

    SuBreakpoint& breakpoint = mBreakpoints[index];
    const int occupied = indexOfLine(breakpoint.path, line);
    if (occupied >= 0 && mBreakpoints.at(occupied).id != id)
    {
        // Two breakpoints landed on one line (for example lines between them were deleted).
        // Keep one row per path/line: the moving breakpoint disappears.
        const QString movingId = breakpoint.id;
        mBreakpoints.removeAt(index);
        save();
        emit breakpointRemoved(movingId);
        emit changed();
        return false;
    }

    const QString normalizedAnchor = anchorText.trimmed();
    if (breakpoint.line == line)
    {
        if (!anchorText.isEmpty())
        {
            setAnchorText(id, normalizedAnchor);
        }
        return true;
    }

    breakpoint.line = line;
    if (!anchorText.isEmpty())
    {
        breakpoint.anchorText = normalizedAnchor;
    }
    save();
    emit breakpointUpdated(breakpoint);
    emit changed();
    return true;
}

bool SuBreakpointManager::setAnchorText(const QString& id, const QString& anchorText)
{
    const int index = indexOfId(id);
    if (index < 0)
    {
        return false;
    }

    const QString normalized = anchorText.trimmed();
    SuBreakpoint& breakpoint = mBreakpoints[index];
    if (breakpoint.anchorText == normalized)
    {
        return true;
    }
    breakpoint.anchorText = normalized;
    save();
    emit breakpointUpdated(breakpoint);
    return true;
}

QString SuBreakpointManager::toggleBreakpoint(const QString& path, int line, const QString& anchorText)
{
    const QString normalized = normalizedPath(path);
    const int index = indexOfLine(normalized, line);
    if (index >= 0)
    {
        const QString id = mBreakpoints.at(index).id;
        removeBreakpoint(id);
        return {};
    }
    return addBreakpoint(normalized, line, {}, {}, anchorText);
}

void SuBreakpointManager::clear()
{
    if (mBreakpoints.isEmpty())
    {
        return;
    }
    mBreakpoints.clear();
    save();
    emit changed();
}

QList<SuBreakpoint> SuBreakpointManager::breakpoints() const
{
    return mBreakpoints;
}

QList<SuBreakpoint> SuBreakpointManager::breakpointsForPath(const QString& path) const
{
    const QString normalized = normalizedPath(path);
    QList<SuBreakpoint> result;
    for (const SuBreakpoint& breakpoint : mBreakpoints)
    {
        if (breakpoint.path == normalized)
        {
            result.append(breakpoint);
        }
    }
    return result;
}

bool SuBreakpointManager::contains(const QString& path, int line) const
{
    return indexOfLine(normalizedPath(path), line) >= 0;
}

bool SuBreakpointManager::isEmpty() const
{
    return mBreakpoints.isEmpty();
}

void SuBreakpointManager::load()
{
    mBreakpoints.clear();
    const QSettings settings = QcwSettings::get();
    const QByteArray stored = settings.value(SettingsKey).toByteArray();
    if (stored.isEmpty())
    {
        return;
    }

    const QJsonDocument document = QJsonDocument::fromJson(stored);
    if (!document.isArray())
    {
        return;
    }

    for (const QJsonValue& value : document.array())
    {
        const QJsonObject object = value.toObject();
        SuBreakpoint breakpoint;
        breakpoint.id = object.value(QStringLiteral("id")).toString();
        breakpoint.path = normalizedPath(object.value(QStringLiteral("path")).toString());
        breakpoint.line = object.value(QStringLiteral("line")).toInt();
        breakpoint.condition = object.value(QStringLiteral("condition")).toString();
        breakpoint.hitCondition = object.value(QStringLiteral("hitCondition")).toString();
        breakpoint.enabled = object.value(QStringLiteral("enabled")).toBool(true);
        breakpoint.anchorText = object.value(QStringLiteral("anchorText")).toString();
        if (breakpoint.id.isEmpty())
        {
            breakpoint.id = newId();
        }
        if (breakpoint.path.isEmpty() || breakpoint.line <= 0 || indexOfLine(breakpoint.path, breakpoint.line) >= 0)
        {
            continue;
        }
        mBreakpoints.append(breakpoint);
    }
}

void SuBreakpointManager::save() const
{
    QJsonArray array;
    for (const SuBreakpoint& breakpoint : mBreakpoints)
    {
        array.append(toJson(breakpoint));
    }
    QSettings settings = QcwSettings::get();
    settings.setValue(SettingsKey, QJsonDocument { array }.toJson(QJsonDocument::Compact));
}

int SuBreakpointManager::indexOfId(const QString& id) const
{
    for (int index = 0; index < mBreakpoints.size(); ++index)
    {
        if (mBreakpoints.at(index).id == id)
        {
            return index;
        }
    }
    return -1;
}

int SuBreakpointManager::indexOfLine(const QString& path, int line) const
{
    for (int index = 0; index < mBreakpoints.size(); ++index)
    {
        if (mBreakpoints.at(index).path == path && mBreakpoints.at(index).line == line)
        {
            return index;
        }
    }
    return -1;
}

QT_END_NAMESPACE
