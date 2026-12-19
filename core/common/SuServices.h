// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"
#include "SuService.h"

#include <QList>
#include <QString>

#include <memory>
#include <type_traits>
#include <typeinfo>

QT_BEGIN_NAMESPACE

/**
 * @enum SuServicePolicy
 * @brief When the host activates a registered service.
 */
enum class SuServicePolicy
{
    /// Started by startEager() before any window is created.
    Eager,
    /// Started by the first ensure<T>() call.
    Lazy
};

/**
 * @enum SuServiceState
 * @brief Lifecycle state of a registered service.
 */
enum class SuServiceState
{
    NotInstalled,
    Constructed,
    Initializing,
    Ready,
    Failed,
    Stopped
};

/**
 * @class SuServices
 * @brief The typed service table and its lifecycle host.
 *
 * @details Services are registered by their contract type:
 *
 * @code
 * SuServices::add<SomeService>(std::make_unique<SomeServiceImpl>());
 * auto* ready = SuServices::get<SomeService>();            // Ready only
 * auto* lazy = SuServices::ensure<LazyService>();          // activates a lazy service
 * @endcode
 *
 * A contract that legitimately has more than one live implementation distinguishes them by an
 * instance key. Language services are the first such contract: one provider per language, so a
 * consumer asks for the language it edits rather than for "the" provider:
 *
 * @code
 * SuServices::add<SuLanguageService>(QStringLiteral("cpp"), std::move(clangd));
 * SuServices::add<SuLanguageService>(QStringLiteral("rust"), std::move(rustAnalyzer));
 * auto* service = SuServices::get<SuLanguageService>(QStringLiteral("rust")); // Ready only
 * @endcode
 *
 * The keyed and unkeyed tables are separate slots. An unkeyed add()/get() addresses only the
 * singleton slot; a service registered under a key is invisible to unkeyed lookup, and vice
 * versa. Lookup by key never falls back to another key; a missing key simply answers null.
 *
 * Registration and lookup use the same type; registering or looking up with an implementation
 * type instead of the contract type is a caller bug. The table lives in `gusucore` so every
 * plugin resolves the same entries; a header-only template slot would split per shared library.
 *
 * The host owns registered services, starts eager services in registration order, stops every
 * ready service in reverse order on shutdown, and deletes them. get() never initializes;
 * ensure() does, and refuses re-entrance and failed services.
 *
 * All functions run on the GUI thread.
 */
class GUSU_EXPORT SuServices
{
public:
    /**
     * @brief Registers @p service under the contract type @p T in the singleton slot.
     * @details @p C must derive from both @p T and SuService. The host takes ownership. A
     * duplicate registration is refused with a warning and @p service is deleted.
     */
    template <typename T, typename C>
    static void add(std::unique_ptr<C> service, SuServicePolicy policy = SuServicePolicy::Eager)
    {
        add<T>(QString {}, std::move(service), policy);
    }

    /**
     * @brief Registers @p service under the contract type @p T and the instance @p key.
     * @details Same ownership and duplicate rules as the unkeyed overload, but keyed and
     * unkeyed registrations occupy separate slots, so a contract may hold one singleton and
     * any number of keyed instances. The key is an opaque consumer-facing id (for language
     * services it is the language id, never the provider name).
     */
    template <typename T, typename C>
    static void add(const QString& key, std::unique_ptr<C> service, SuServicePolicy policy = SuServicePolicy::Eager)
    {
        static_assert(std::is_base_of_v<SuService, C>, "a service implementation must derive from SuService");
        static_assert(std::is_base_of_v<T, C>, "a service implementation must implement the registered contract type");

        C* implementation = service.get();
        T* typed = static_cast<T*>(implementation);
        addEntry(typeid(T), key, std::unique_ptr<SuService> { std::move(service) }, static_cast<void*>(typed), policy);
    }

    /// Returns the singleton service when it is Ready; never initializes it. Null otherwise.
    template <typename T>
    static T* get()
    {
        return get<T>(QString {});
    }

    /// Returns the service registered under @p key when it is Ready; null otherwise.
    template <typename T>
    static T* get(const QString& key)
    {
        return static_cast<T*>(service(typeid(T), key, false));
    }

    /// Activates and returns a lazy singleton service, or the Ready one. Null on failure.
    template <typename T>
    static T* ensure()
    {
        return ensure<T>(QString {});
    }

    /// Activates and returns the lazy service registered under @p key. Null on failure.
    template <typename T>
    static T* ensure(const QString& key)
    {
        return static_cast<T*>(service(typeid(T), key, true));
    }

    /// The lifecycle state of the singleton @p T, or NotInstalled.
    template <typename T>
    static SuServiceState state()
    {
        return state<T>(QString {});
    }

    /// The lifecycle state of @p T under @p key, or NotInstalled.
    template <typename T>
    static SuServiceState state(const QString& key)
    {
        return stateOf(typeid(T), key);
    }

    /**
     * @brief Every Ready service registered under the contract type @p T, in registration order.
     * @details Keyed and unkeyed registrations are both included. This is how a workspace-wide
     * change (for example files written by Search/Rename) reaches every language provider
     * without knowing their keys.
     */
    template <typename T>
    static QList<T*> all()
    {
        QList<T*> result;
        for (void* typed : readyServices(typeid(T)))
        {
            result.append(static_cast<T*>(typed));
        }
        return result;
    }

    /// Initializes and starts every eager service in registration order.
    static bool startEager(QString* error = nullptr);

    /// Stops ready services in reverse order, then deletes every registered service.
    static void shutdown();

    /// Equivalent to shutdown(); lets a test start from an empty table.
    static void resetForTesting();

    /// The error recorded by the last failed activation.
    static QString lastError();

private:
    static void addEntry(const std::type_info& type, const QString& key, std::unique_ptr<SuService> service,
                         void* typed, SuServicePolicy policy);
    static void* service(const std::type_info& type, const QString& key, bool activate);
    static SuServiceState stateOf(const std::type_info& type, const QString& key);
    static QList<void*> readyServices(const std::type_info& type);
};

QT_END_NAMESPACE
