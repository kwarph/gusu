// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <QLatin1String>

QT_BEGIN_NAMESPACE

/**
 * @struct SuEditorViewTypes
 * @brief Stable view type ids of the editor plugins.
 *
 * @details A saved session names its tabs by these ids and QcwWindow recreates them through the
 * matching QcwViewCreator, so the strings must never change once shipped. They live here so the
 * editor plugins, the editor service and any consumer can share them without linking to each
 * other.
 */
struct SuEditorViewTypes
{
    /// Plain-text editor for every file no language plugin claims.
    static constexpr QLatin1String GenericEditor { "gusu.SuGenericEditor" };

    /// C/C++ editor.
    static constexpr QLatin1String CppEditor { "gusu.SuCppEditor" };

    /// CMake build-file editor.
    static constexpr QLatin1String CmakeEditor { "gusu.SuCmakeEditor" };

    /// Meson build-file editor.
    static constexpr QLatin1String MesonEditor { "gusu.SuMesonEditor" };

    /// Makefile editor.
    static constexpr QLatin1String MakeEditor { "gusu.SuMakeEditor" };

    /// TOML editor. The id keeps its Cargo-specific spelling so saved sessions restore.
    static constexpr QLatin1String TomlEditor { "gusu.SuCargoTomlEditor" };

    /// JSON editor.
    static constexpr QLatin1String JsonEditor { "gusu.SuJsonEditor" };

    /// YAML editor.
    static constexpr QLatin1String YamlEditor { "gusu.SuYamlEditor" };

    /// Markdown editor; source, live preview and heading Outline.
    static constexpr QLatin1String MarkdownEditor { "gusu.SuMarkdownEditor" };

    /// SQL editor; syntax, folding, project-local DDL language intelligence and Outline.
    static constexpr QLatin1String SqlEditor { "gusu.SuSqlEditor" };

    /// Rust editor.
    static constexpr QLatin1String RustEditor { "gusu.SuRustEditor" };

    /// Python editor.
    static constexpr QLatin1String PythonEditor { "gusu.SuPythonEditor" };

    /// Read-only image viewer editor; opens local image files in the editor area.
    static constexpr QLatin1String ImageEditor { "gusu.SuImageEditor" };

    /// XML editor.
    static constexpr QLatin1String XmlEditor { "gusu.SuXmlEditor" };

    /// Shell script editor.
    static constexpr QLatin1String ShellEditor { "gusu.SuShellEditor" };

    /// CSS editor.
    static constexpr QLatin1String CssEditor { "gusu.SuCssEditor" };

    /// HTML editor.
    static constexpr QLatin1String HtmlEditor { "gusu.SuHtmlEditor" };
};

QT_END_NAMESPACE
