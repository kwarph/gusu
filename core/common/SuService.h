// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <QString>

QT_BEGIN_NAMESPACE

/**
 * @class SuService
 * @brief Lifecycle interface implemented by every host-managed service.
 *
 * @details This is a pure C++ interface, not a QObject: a concrete service adds QObject (and
 * its protocol signals) only when it needs them. The host knows nothing beyond this interface;
 * it never includes a concrete service header.
 *
 * A service moves through Constructed -> Initializing -> Ready and, on shutdown, Stopped.
 * initialize() prepares dependencies and may fail; start() begins producing or accepting data
 * and may fail. stop() must be safe to call once for a service that reached Ready and must not
 * throw or fail shutdown.
 */
class SuService
{
public:
    static constexpr QLatin1String Category { "Service" };

    virtual ~SuService() = default;

    /// Stable, human-readable name used in diagnostics and error messages.
    virtual QString serviceName() const = 0;

    /// Prepares the service. Called once, before start(); may fail.
    virtual bool initialize(QString* error = nullptr)
    {
        Q_UNUSED(error);
        return true;
    }

    /// Starts the service. Called once after a successful initialize(); may fail.
    virtual bool start(QString* error = nullptr)
    {
        Q_UNUSED(error);
        return true;
    }

    /// Stops the service. Called once for a service that reached Ready.
    virtual void stop()
    {
    }
};

QT_END_NAMESPACE
