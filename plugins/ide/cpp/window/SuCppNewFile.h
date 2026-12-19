// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuCppTemplates.h"

#include <QString>
#include <QStringList>

QT_BEGIN_NAMESPACE

/**
 * @class SuCppNewFile
 * @brief Creates a C/C++ class pair or a single header/source file from a template.
 *
 * @details File > New > C++ Class / C/C++ Header File / C/C++ Source File all end up here. The
 * class template writes two files (`Name.h` and `Name.cpp`), the two file templates write one.
 * Nothing is ever overwritten: a target that already exists turns into an error naming that file,
 * and a failure halfway through removes the files created so far, so a dialog that reports an
 * error leaves no half-created class behind.
 *
 * The text comes from `SuCppTemplates` (settings override, else the built-in default) and is
 * expanded by `SuTextTemplate`. The project name is a parameter rather than a lookup so the
 * caller decides which project a new file belongs to, and so this class stays testable without a
 * workspace.
 *
 * @note Build-file synchronization is driven by the caller through `SuProjectBuildFileSync`;
 *       this class only creates the files.
 *
 * @see SuCppTemplates, SuTextTemplate, SuCppNewFileDialog
 */
class SuCppNewFile
{
public:
    /// What File > New creates.
    enum class Kind
    {
        Class,  ///< A class declaration and its definition, `Name.h` + `Name.cpp`.
        Header, ///< One header file, `Name.h`.
        Source  ///< One source file, `Name.cpp`.
    };

    /// The outcome of one create() call.
    struct Outcome
    {
        /// The files that were created, in creation order; empty when @c error is set.
        QStringList paths;
        /// A translated reason the creation failed; empty on success.
        QString error;

        bool ok() const
        {
            return error.isEmpty();
        }
    };

    SuCppNewFile() = delete;

    /// True when @p name can be used as a C++ class name (an identifier, not a keyword).
    static bool isValidClassName(const QString& name);

    /// True when @p name is acceptable as a file name stem (no separators, not empty).
    static bool isValidFileStem(const QString& name);

    /**
     * @brief The include guard derived from @p fileName.
     * @details Upper-cases the text, turns every run of characters outside `A-Z0-9` into one `_`,
     *          and prefixes a leading `_` with `X`, which keeps the result a legal macro name.
     */
    static QString guardFor(const QString& fileName);

    /**
     * @brief The file names create() would write, for a dialog preview.
     * @return Empty when @p name is not valid for @p kind.
     */
    static QStringList fileNames(Kind kind, const QString& name);

    /**
     * @brief Writes the files for @p kind into @p directory.
     * @param kind What to create.
     * @param directory The target directory; must exist.
     * @param name The class name (Class) or the file name stem (Header/Source).
     * @param namespaceName The namespace to wrap the class in; empty writes none. Only the
     *        Class kind asks for it, and the file templates simply see an empty value.
     * @param projectName The project that contains @p directory, for `${project}`; may be empty.
     * @return The created paths, or the reason nothing was created.
     */
    static Outcome create(Kind kind,
                          const QString& directory,
                          const QString& name,
                          const QString& namespaceName,
                          const QString& projectName);
};

QT_END_NAMESPACE
