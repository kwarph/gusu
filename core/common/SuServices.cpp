// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuServices.h"

#include <QDebug>

#include <map>
#include <typeindex>
#include <utility>
#include <vector>

QT_BEGIN_NAMESPACE

namespace
{

struct Entry
{
    std::type_index type;
    /// The instance key; empty is the contract's singleton slot.
    QString key;
    std::unique_ptr<SuService> service;
    void* typed { nullptr };
    SuServicePolicy policy { SuServicePolicy::Eager };
    SuServiceState state { SuServiceState::Constructed };
    QString error;
};

struct Host
{
    std::vector<Entry> entries;
    /// (contract type, instance key) -> index into entries.
    std::map<std::pair<std::type_index, QString>, std::size_t> index;
    QString lastError;
    bool eagerStarted { false };
};

Host& host()
{
    static Host instance;
    return instance;
}

QString entryName(const Entry& entry)
{
    return entry.service ? entry.service->serviceName() : QStringLiteral("<deleted>");
}

bool activateEntry(Entry& entry, QString* error)
{
    if (entry.state == SuServiceState::Ready)
    {
        return true;
    }
    if (entry.state != SuServiceState::Constructed)
    {
        if (error)
        {
            *error = QStringLiteral("service '%1' cannot be activated from state %2")
                         .arg(entryName(entry))
                         .arg(static_cast<int>(entry.state));
        }
        return false;
    }

    entry.state = SuServiceState::Initializing;
    QString failure;
    if (!entry.service->initialize(&failure))
    {
        entry.state = SuServiceState::Failed;
        entry.error = failure.isEmpty() ? QStringLiteral("initialize() failed") : failure;
        if (error)
        {
            *error = entry.error;
        }
        return false;
    }
    if (!entry.service->start(&failure))
    {
        entry.state = SuServiceState::Failed;
        entry.error = failure.isEmpty() ? QStringLiteral("start() failed") : failure;
        if (error)
        {
            *error = entry.error;
        }
        return false;
    }

    entry.state = SuServiceState::Ready;
    return true;
}

Entry* findEntry(const std::type_info& type, const QString& key)
{
    Host& state = host();
    const auto it = state.index.find({ std::type_index { type }, key });
    if (it == state.index.end())
    {
        return nullptr;
    }
    return &state.entries.at(it->second);
}

} // namespace

void SuServices::addEntry(const std::type_info& type,
                          const QString& key,
                          std::unique_ptr<SuService> service,
                          void* typed,
                          SuServicePolicy policy)
{
    Host& state = host();
    const std::pair<std::type_index, QString> slot { std::type_index { type }, key };
    if (state.index.find(slot) != state.index.end())
    {
        qWarning().noquote() << "SuServices: refusing duplicate registration for" << type.name()
                             << (key.isEmpty() ? QStringLiteral("<singleton>") : QStringLiteral("'%1'").arg(key));
        return;
    }

    if (policy == SuServicePolicy::Eager && state.eagerStarted)
    {
        qWarning().noquote() << "SuServices: eager service" << service->serviceName()
                             << "was registered after startEager(); register it while plugins load, or use the lazy policy";
    }

    Entry entry { std::type_index { type }, key, std::move(service), typed, policy, SuServiceState::Constructed,
                  QString {} };

    state.index.emplace(slot, state.entries.size());
    state.entries.push_back(std::move(entry));
}

void* SuServices::service(const std::type_info& type, const QString& key, bool shouldActivate)
{
    Entry* entry = findEntry(type, key);
    if (!entry)
    {
        return nullptr;
    }
    if (entry->state == SuServiceState::Ready)
    {
        return entry->typed;
    }
    if (!shouldActivate || entry->state != SuServiceState::Constructed)
    {
        return nullptr;
    }

    QString failure;
    if (!activateEntry(*entry, &failure))
    {
        Host& state = host();
        state.lastError = QStringLiteral("%1: %2").arg(entryName(*entry), failure);
        qWarning().noquote() << "SuServices: activation failed:" << state.lastError;
        return nullptr;
    }
    return entry->typed;
}

SuServiceState SuServices::stateOf(const std::type_info& type, const QString& key)
{
    Entry* entry = findEntry(type, key);
    return entry ? entry->state : SuServiceState::NotInstalled;
}

QList<void*> SuServices::readyServices(const std::type_info& type)
{
    QList<void*> result;
    Host& state = host();
    const std::type_index wanted { type };
    for (Entry& entry : state.entries)
    {
        if (entry.type == wanted && entry.state == SuServiceState::Ready)
        {
            result.append(entry.typed);
        }
    }
    return result;
}

bool SuServices::startEager(QString* error)
{
    Host& state = host();
    state.eagerStarted = true;

    for (Entry& entry : state.entries)
    {
        if (entry.policy != SuServicePolicy::Eager || entry.state == SuServiceState::Ready)
        {
            continue;
        }

        QString failure;
        if (!activateEntry(entry, &failure))
        {
            state.lastError = QStringLiteral("%1: %2").arg(entryName(entry), failure);
            qWarning().noquote() << "SuServices: eager start failed:" << state.lastError;
            if (error)
            {
                *error = state.lastError;
            }
            return false;
        }
    }

    state.lastError.clear();
    return true;
}

void SuServices::shutdown()
{
    Host& state = host();
    state.eagerStarted = false;
    for (auto it = state.entries.rbegin(); it != state.entries.rend(); ++it)
    {
        if (it->state == SuServiceState::Ready)
        {
            it->service->stop();
            it->state = SuServiceState::Stopped;
        }
    }

    state.entries.clear();
    state.index.clear();
}

void SuServices::resetForTesting()
{
    shutdown();
    host().lastError.clear();
}

QString SuServices::lastError()
{
    return host().lastError;
}

QT_END_NAMESPACE
