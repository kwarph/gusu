// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuProcessRegistry.h"

#include <QUuid>

#include <algorithm>

QT_BEGIN_NAMESPACE

SuProcessRegistry* SuProcessRegistry::instance()
{
    static SuProcessRegistry registry;
    return &registry;
}

SuProcessRegistry::SuProcessRegistry(QObject* parent) :
    QObject { parent }
{
}

QString SuProcessRegistry::addProcess(const SuProcessInfo& info, StopCallback stop)
{
    Entry entry;
    entry.info = info;
    entry.info.id = info.id.isEmpty() ? QUuid::createUuid().toString(QUuid::WithoutBraces) : info.id;
    entry.stop = std::move(stop);
    if (entry.info.startedAt.isNull())
    {
        entry.info.startedAt = QDateTime::currentDateTimeUtc();
    }

    mEntries.append(entry);
    std::sort(mEntries.begin(), mEntries.end(), [](const Entry& left, const Entry& right)
    {
        return left.info.startedAt < right.info.startedAt;
    });
    emit processAdded(entry.info);
    return entry.info.id;
}

void SuProcessRegistry::removeProcess(const QString& id)
{
    const auto it = std::find_if(mEntries.begin(), mEntries.end(), [&id](const Entry& entry)
    {
        return entry.info.id == id;
    });
    if (it == mEntries.end())
    {
        return;
    }
    mEntries.erase(it);
    emit processRemoved(id);
}

void SuProcessRegistry::setState(const QString& id, SuProcessState state)
{
    for (Entry& entry : mEntries)
    {
        if (entry.info.id == id)
        {
            if (entry.info.state == state)
            {
                return;
            }
            entry.info.state = state;
            emit processChanged(entry.info);
            return;
        }
    }
}

void SuProcessRegistry::requestStop(const QString& id, bool force)
{
    const auto it = std::find_if(mEntries.begin(), mEntries.end(), [&id](const Entry& entry)
    {
        return entry.info.id == id;
    });
    if (it == mEntries.end() || !it->stop)
    {
        return;
    }
    it->stop(force);
}

QList<SuProcessInfo> SuProcessRegistry::processes() const
{
    QList<SuProcessInfo> result;
    result.reserve(mEntries.size());
    for (const Entry& entry : mEntries)
    {
        result.append(entry.info);
    }
    return result;
}

QT_END_NAMESPACE
