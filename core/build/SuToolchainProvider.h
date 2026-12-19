// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuBuildDescriptors.h"
#include "SuGlobal.h"

#include <QMap>
#include <QString>
#include <QVariantMap>

QT_BEGIN_NAMESPACE

/**
 * @class SuToolchainProvider
 * @brief A language toolchain (C/C++, Rust, ...) independent of the build system.
 *
 * @details CMake can use GCC or Clang, Cargo uses rustc; the build system and the toolchain
 * are therefore separate plugins. The provider declares its tools/options and may validate
 * them; the build-system adapter reads the resolved `toolchainOptions`/`tools` from the
 * request. Implementations are plugins in the `Toolchain` category.
 */
class SuToolchainProvider
{
public:
    static constexpr QLatin1String Category { "Toolchain" };

    virtual ~SuToolchainProvider() = default;

    virtual SuToolchainDescriptor descriptor() const = 0;

    /// Validates the resolved option map before a build starts.
    virtual bool validate(const QVariantMap& options, QString* error = nullptr) const
    {
        Q_UNUSED(options);
        if (error)
        {
            error->clear();
        }
        return true;
    }

    /// Extra environment variables the adapter should give its commands (CC, RUSTC, ...).
    virtual QMap<QString, QString> environment(const QVariantMap& options) const
    {
        Q_UNUSED(options);
        return {};
    }
};

QT_END_NAMESPACE

#define SuToolchainProvider_iid "org.gusu.SuToolchainProvider/1.0"
Q_DECLARE_INTERFACE(SuToolchainProvider, SuToolchainProvider_iid)
