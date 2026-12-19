// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <QLatin1String>
#include <QString>
#include <QStringList>

QT_BEGIN_NAMESPACE

/**
 * @struct SuRustAnalyzerSettings
 * @brief The rust-analyzer settings read when the service starts.
 *
 * @details Keys live under `gusu/lsp/rust-analyzer/` so the clangd namespace stays independent.
 * A change applies to new sessions; an already-running server keeps its arguments until it is
 * restarted.
 */
struct SuRustAnalyzerSettings
{
    static constexpr QLatin1String ExecutableKey { "gusu/lsp/rust-analyzer/executable" };
    static constexpr QLatin1String ExtraArgumentsKey { "gusu/lsp/rust-analyzer/extraArguments" };
    static constexpr QLatin1String CheckOnSaveKey { "gusu/lsp/rust-analyzer/checkOnSave" };
    static constexpr QLatin1String CheckCommandKey { "gusu/lsp/rust-analyzer/checkCommand" };

    QString executable;
    QStringList extraArguments;

    /// Whether rust-analyzer runs cargo check on save. Off by default: the check races gusu's
    /// own Cargo build for `target/`, and the server already reports diagnostics for open files.
    bool checkOnSave { false };

    /// `check` or `clippy`, used only when checkOnSave is on.
    QString checkCommand { QStringLiteral("check") };

    static SuRustAnalyzerSettings load();

    /// The executable to start, or an empty string when it cannot be found.
    QString resolvedExecutable() const;
};

QT_END_NAMESPACE
