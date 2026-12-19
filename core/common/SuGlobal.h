// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <QtGlobal>

/**
 * @brief Export macro for the Gusu core library.
 *
 * @details Handles symbol visibility for shared libraries.
 * - When building the library (GUSU_LIBRARY defined), symbols are exported.
 * - When using the library, symbols are imported.
 * - For static builds (GUSU_STATIC_LIBRARY defined), the macro is empty.
 */
#ifndef GUSU_STATIC_LIBRARY
#ifdef GUSU_LIBRARY
#define GUSU_EXPORT Q_DECL_EXPORT
#else
#define GUSU_EXPORT Q_DECL_IMPORT
#endif
#else
#define GUSU_EXPORT
#endif
