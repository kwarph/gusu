// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuBuildSettingField.h"
#include "SuCompilerEntry.h"
#include "SuGlobal.h"

#include <QList>
#include <QString>
#include <QStringList>

#include <functional>

QT_BEGIN_NAMESPACE

/**
 * @struct SuBuildToolSpec
 * @brief One executable a build system or toolchain provider needs.
 *
 * @details The plugin declares the names, environment variable and version argument; core's
 * discovery only follows the spec, so adding Cargo/rustc does not touch a hard-coded tool list.
 */
struct GUSU_EXPORT SuBuildToolSpec
{
    QString id;    ///< Stable tool id, e.g. "cmake", "cargo", "rustc".
    QString label; ///< UI label.
    QString description;
    QStringList executableNames; ///< Names searched on PATH and in common directories.
    QString environmentVariable; ///< Optional override variable (CMAKE, CARGO, CC, ...).
    QString versionArgument { QStringLiteral("--version") };
    bool required { true };
};

/// Metadata a build-system adapter contributes.
struct GUSU_EXPORT SuBuildSystemDescriptor
{
    QString id;                 ///< "cmake", "cargo", ...
    QString displayName;        ///< "CMake", "Cargo"
    QString defaultToolchainId; ///< "cpp", "rust", ...; empty means none.
    QList<SuBuildToolSpec> tools;
    QList<SuBuildSettingField> options;
    bool hasConfigureStep { true };
    /// False for interpreted projects with no compile/build phase. An action with no commands
    /// then completes successfully ("Nothing to build/configure") instead of failing.
    bool hasBuildStep { true };
    /// Optional page preview: the configure arguments a selected compiler entry produces.
    /// The adapter owns the real argument list; this only renders it in Preferences.
    std::function<QStringList(const SuCompilerEntry&)> toolchainPreview;
};

/// One compiler family a toolchain provider can detect (GCC, Clang, MinGW, MSVC, ...).
struct GUSU_EXPORT SuCompilerKind
{
    QString id;                    ///< "gcc", "clang", "mingw", "msvc"
    QString displayName;           ///< "GCC", "Clang", ...
    QStringList cCompilerNames;    ///< { "gcc", "cc" }; versioned names are discovered too.
    QStringList cxxCompilerNames;  ///< { "g++", "c++" }
    QString versionArgument { QStringLiteral("--version") };
    QString targetArgument { QStringLiteral("-dumpmachine") };
};

/// Metadata a language toolchain provider contributes.
struct GUSU_EXPORT SuToolchainDescriptor
{
    QString id;          ///< "cpp", "rust"
    QString displayName; ///< "C/C++", "Rust"
    QString languageId;  ///< "cpp", "rust"; for future editor/LSP resolution.
    QList<SuBuildToolSpec> tools;
    QList<SuBuildSettingField> options;
    QList<SuCompilerKind> compilerKinds; ///< Families the Tool Chains page can detect.
    /// True when the selected entry is an interpreter from SuInterpreterStore rather than a
    /// compiler pair from SuCompilerStore. Python is the first provider to set this.
    bool entriesAreInterpreters { false };
};

QT_END_NAMESPACE
