// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <QString>

QT_BEGIN_NAMESPACE

/**
 * @struct SuCppOutlineDisplay
 * @brief The row text of a C/C++ Outline row: the name first, then its type or signature.
 *
 * @details The Outline uses the declaration style — <tt>name : type</tt> for data and
 * <tt>name(params) const : returnType</tt> for callables — because it is the established IDE
 * outline convention (reference C/C++ IDEs) and because @c -> already means member access in C++,
 * so "mListView -> QListView" would read as an expression rather than as a type.
 *
 * clangd gives the type, not the declaration: a field's detail is its type ("Extra *"), a
 * function's detail is its function type ("int () const", "void (int)", "int &()"), a
 * constructor's is "()", a destructor's is empty. text() splits the function type, moves the
 * parameters next to the name and leaves the cv/ref qualifiers there, so the row reads
 * "width() const : int". Parameter names are not available from the server and are not shown.
 */
struct SuCppOutlineDisplay
{
    /**
     * @brief The row text for one symbol.
     * @param kind The LSP SymbolKind clangd reported.
     * @param name The row name; an already-substituted "(anonymous)" for an empty symbol name.
     * @param detail clangd's detail string; may be empty.
     */
    static QString text(int kind, const QString& name, const QString& detail);
};

QT_END_NAMESPACE
