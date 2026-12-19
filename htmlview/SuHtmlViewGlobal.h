// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <QtGlobal>

/**
 * @brief Export macro for the gusuhtmlview library.
 *
 * @details Handles symbol visibility for the shared library.
 * - When building the library (GUSUHTMLVIEW_LIBRARY defined), symbols are exported.
 * - When using the library, symbols are imported.
 * - For static builds (GUSUHTMLVIEW_STATIC_LIBRARY defined), the macro is empty.
 */
#ifndef GUSUHTMLVIEW_STATIC_LIBRARY
#ifdef GUSUHTMLVIEW_LIBRARY
#define GUSUHTMLVIEW_EXPORT Q_DECL_EXPORT
#else
#define GUSUHTMLVIEW_EXPORT Q_DECL_IMPORT
#endif
#else
#define GUSUHTMLVIEW_EXPORT
#endif
