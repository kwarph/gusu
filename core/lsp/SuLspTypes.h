// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <QString>

QT_BEGIN_NAMESPACE

/**
 * @struct SuLspProject
 * @brief One project a provider's root discovery may use as an upper search boundary.
 */
struct SuLspProject
{
    QString name;
    QString location;
};

/**
 * @struct SuLspRoot
 * @brief The session a document belongs to, as decided by the provider.
 *
 * @details @c root is the directory the server treats as its workspace. @c auxiliary is
 * provider-defined data that must also key the session: a C/C++ provider puts the
 * compile-commands directory here, so two documents with the same root but different compile
 * databases still get separate servers; a provider that needs no extra key leaves it empty. @c projectName is the containing gusu project
 * (empty outside a project) and is used for project-removal and root-boundary decisions.
 */
struct SuLspRoot
{
    QString root;
    QString auxiliary;
    QString projectName;
};

QT_END_NAMESPACE
