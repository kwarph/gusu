// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuBuildDescriptors.h"
#include "SuCompilerEntry.h"
#include "SuGlobal.h"

#include <QList>
#include <QString>

QT_BEGIN_NAMESPACE

/**
 * @struct SuCompilerScanner
 * @brief Finds compiler pairs and fills a SuCompilerEntry from a C++ compiler executable.
 *
 * @details The provider declares the families (SuCompilerKind); this helper searches PATH and
 * the common install directories, including versioned names such as `g++-13`, probes the
 * version and target triple, and derives the ABI string. It never writes settings; the page
 * decides what to persist.
 */
struct GUSU_EXPORT SuCompilerScanner
{
    /// Every executable matching the names in @p kind, versioned variants included.
    static QStringList findCompilers(const SuCompilerKind& kind);

    /// Probes @p cxxCompiler as a @p kind compiler; an invalid entry when it is not usable.
    static SuCompilerEntry probe(const QString& cxxCompiler, const SuCompilerKind& kind);

    /// Scans every kind in order; entries are deduplicated by absolute C++ compiler path.
    static QList<SuCompilerEntry> scan(const QList<SuCompilerKind>& kinds);

    /// Every `rustup toolchain list` entry, with its rustc path, host triple and release.
    static QList<SuCompilerEntry> scanRustup();

    /// A manual Rust toolchain: probes @p rustcPath with `-vV`; @p toolchainName may be empty.
    static SuCompilerEntry probeRustc(const QString& rustcPath, const QString& toolchainName = {});

    /// The QtCreator-style ABI string derived from a compiler target triple.
    static QString abiForTarget(const QString& targetTriple);
};

QT_END_NAMESPACE
