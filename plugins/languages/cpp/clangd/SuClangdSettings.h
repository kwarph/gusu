// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <QLatin1String>
#include <QString>
#include <QStringList>

QT_BEGIN_NAMESPACE

/**
 * @struct SuClangdSettings
 * @brief The clangd settings read from QcwSettings at session start.
 *
 * @details The keys are read with defaults when a clangd session starts, so a change applies to
 * sessions started after it; an already-running server keeps its arguments until the session is
 * restarted. The key prefix is `gusu/lsp/clangd/`; other language servers use sibling namespaces.
 */
struct SuClangdSettings
{
    static constexpr QLatin1String ExecutableKey { "gusu/lsp/clangd/executable" };
    static constexpr QLatin1String ExtraArgumentsKey { "gusu/lsp/clangd/extraArguments" };
    static constexpr QLatin1String FallbackStyleKey { "gusu/lsp/clangd/fallbackStyle" };
    static constexpr QLatin1String BackgroundIndexKey { "gusu/lsp/clangd/backgroundIndex" };
    static constexpr QLatin1String DefaultFallbackStyle { "LLVM" };

    QString executable;
    QStringList extraArguments;

    /// clang-format style used when no `.clang-format` is found. A project file always wins.
    QString fallbackStyle { DefaultFallbackStyle };

    /// Whether clangd keeps a project background index. On by default: cross-file Find
    /// References depends on it.
    bool backgroundIndex { true };

    static SuClangdSettings load();

    /// The clang-format presets offered as the clangd fallback style.
    static QStringList fallbackStyles();

    /// The executable to start, or an empty string when it cannot be found.
    QString resolvedExecutable() const;
};

QT_END_NAMESPACE
