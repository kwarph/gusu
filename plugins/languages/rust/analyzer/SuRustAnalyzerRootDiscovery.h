// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuLspTypes.h"

#include <QList>
#include <QString>

QT_BEGIN_NAMESPACE

/**
 * @class SuRustAnalyzerRootDiscovery
 * @brief Finds the Cargo (or rust-project.json) root for one Rust file.
 *
 * @details The search starts at the file's directory and never crosses above the containing
 * gusu project. The nearest `Cargo.toml` or `rust-project.json` defines the root; a workspace
 * member is fine because rust-analyzer runs `cargo metadata` and finds the workspace itself.
 * Without a marker the containing project root is used, then the file's directory. This mirrors
 * the clangd discovery boundary rules so a stray marker above the project cannot capture a file.
 *
 * The function is pure filesystem logic so it can be tested without a project manager.
 */
class SuRustAnalyzerRootDiscovery
{
public:
    static SuLspRoot discover(const QString& filePath, const QList<SuLspProject>& projects);
};

QT_END_NAMESPACE
