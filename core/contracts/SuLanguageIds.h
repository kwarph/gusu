// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <QLatin1String>

QT_BEGIN_NAMESPACE

/**
 * @struct SuLanguageIds
 * @brief Stable ids of the languages a language service can be registered under.
 *
 * @details These are the instance keys of the `SuLanguageService` contract in SuServices, and
 * the language ids a provider advertises in its LSP `didOpen` notification. They are language
 * names, not provider names: a consumer asks for the language it edits and never needs to know
 * whether clangd or rust-analyzer answers.
 *
 * New languages append a constant; the strings are user-visible in settings and stable.
 */
struct SuLanguageIds
{
    static constexpr QLatin1String Cpp { "cpp" };
    static constexpr QLatin1String Rust { "rust" };
    static constexpr QLatin1String Python { "python" };
    static constexpr QLatin1String Sql { "sql" };
};

QT_END_NAMESPACE
