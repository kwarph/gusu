// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"

#include <QList>
#include <QString>
#include <QStringList>

QT_BEGIN_NAMESPACE

class QJsonObject;

/**
 * @struct SuCompilerEntry
 * @brief One compiler "tool chain" the user can pick for a build.
 *
 * @details A language toolchain provider (`cpp`, `rust`) owns a list of these. Unlike
 * `SuToolchainProvider`, which is the plugin providing language-level tool discovery, an entry
 * is a concrete compiler pair (C and C++) such as GCC or Clang. The list is machine-wide and
 * lives in workspace settings; a build system stores only the selected entry id.
 */
struct GUSU_EXPORT SuCompilerEntry
{
    QString id;      ///< "auto/gcc/usr/bin/g++" or "manual/<uuid>".
    QString name;    ///< "GCC (x86 64bit at /usr/bin/gcc)".
    QString type;    ///< "GCC" / "Clang" / "MinGW" / "MSVC".
    QString cCompiler;
    QString cxxCompiler;
    QStringList platformCodegenFlags;
    QStringList platformLinkerFlags;
    QString abi;          ///< "x86-linux-generic-elf-64bit".
    QString targetTriple; ///< The compiler's -dumpmachine result.
    /// Rust only: the rustup toolchain name (RUSTUP_TOOLCHAIN). Empty for C/C++.
    QString toolchainName;
    QString toolchainFile;
    QString sysroot;
    QString version;
    QString source; ///< "auto" / "manual".

    bool isValid() const
    {
        return !id.isEmpty() && !cxxCompiler.isEmpty();
    }

    QJsonObject toJson() const;
    static SuCompilerEntry fromJson(const QJsonObject& object);
};

/// JSON array <-> entry list, used by SuCompilerStore and the preferences page.
GUSU_EXPORT QList<SuCompilerEntry> compilerEntriesFromJson(const QString& json);
GUSU_EXPORT QString compilerEntriesToJson(const QList<SuCompilerEntry>& entries);

QT_END_NAMESPACE
