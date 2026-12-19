// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <QLatin1String>
#include <QString>
#include <QStringList>
#include <QcwSettings.h>

QT_BEGIN_NAMESPACE

/**
 * @struct SuCppTemplates
 * @brief Setting keys, placeholders and built-in text of the C/C++ new-file templates.
 *
 * @details The C++ window creates new files from these templates (File > New > C++ Class /
 * C/C++ Header File / C/C++ Source File), and the C/C++ support plugin edits the same four texts
 * in the preferences. Both plugins compile this header, so the keys and the defaults have one
 * definition and cannot drift apart.
 *
 * A template is plain text plus `${placeholder}` references; @c SuTextTemplate expands them.
 * The values every template may use are:
 *
 * | Placeholder | Value |
 * |---|---|
 * | `${name}` | the class name, or the file name's stem for the two file templates |
 * | `${namespace}` | the namespace typed in the New C++ Class dialog; empty when none is entered |
 * | `${namespaceOpen}` | `namespace <ns> {` and a newline, empty when no namespace is entered |
 * | `${namespaceClose}` | `} // namespace <ns>` and a newline, empty when no namespace is entered |
 * | `${guard}` | the include guard derived from the file name, e.g. `FOO_BAR_H` |
 * | `${year}` | the current year, four digits |
 * | `${user}` | the login name of the user running the IDE, when known |
 * | `${project}` | the name of the project that contains the new file, when known |
 *
 * `${namespaceOpen}`/`${namespaceClose}` carry their newline on purpose: a template puts each on
 * a line of its own, and with no namespace configured the line stays blank. That is the cost of
 * a template engine without conditional sections, and it keeps a user-edited template readable.
 */
struct SuCppTemplates
{
    // --- Setting keys ------------------------------------------------------------------

    /// The class declaration template (the header half of C++ Class).
    static constexpr QLatin1String ClassHeaderKey { "gusu/cpp/templates/classHeader" };

    /// The class definition template (the source half of C++ Class).
    static constexpr QLatin1String ClassSourceKey { "gusu/cpp/templates/classSource" };

    /// The template of a C/C++ header file created on its own.
    static constexpr QLatin1String HeaderFileKey { "gusu/cpp/templates/headerFile" };

    /// The template of a C/C++ source file created on its own.
    static constexpr QLatin1String SourceFileKey { "gusu/cpp/templates/sourceFile" };

    // --- Placeholder names -------------------------------------------------------------

    static constexpr QLatin1String Name { "name" };
    static constexpr QLatin1String Namespace { "namespace" };
    static constexpr QLatin1String NamespaceOpen { "namespaceOpen" };
    static constexpr QLatin1String NamespaceClose { "namespaceClose" };
    static constexpr QLatin1String Guard { "guard" };
    static constexpr QLatin1String Year { "year" };
    static constexpr QLatin1String User { "user" };
    static constexpr QLatin1String Project { "project" };

    /// Every placeholder a template may use, in the order the documentation lists them.
    static QStringList placeholderNames()
    {
        return { QString(Name),         QString(Namespace), QString(NamespaceOpen), QString(NamespaceClose),
                 QString(Guard),        QString(Year),      QString(User),           QString(Project) };
    }

    // --- Built-in text -----------------------------------------------------------------
    //
    // These are the defaults the settings fall back to; a user override replaces the whole text.
    // The class templates assume the header sits next to its source, which is what File > New
    // creates; a user who moves files around edits the template.

    static QString defaultClassHeader()
    {
        return QStringLiteral("#pragma once\n"
                              "\n"
                              "${namespaceOpen}class ${name}\n"
                              "{\n"
                              "public:\n"
                              "    ${name}();\n"
                              "    ~${name}();\n"
                              "};\n"
                              "${namespaceClose}");
    }

    static QString defaultClassSource()
    {
        return QStringLiteral("#include \"${name}.h\"\n"
                              "\n"
                              "${namespaceOpen}${name}::${name}()\n"
                              "{\n"
                              "}\n"
                              "\n"
                              "${name}::~${name}()\n"
                              "{\n"
                              "}\n"
                              "${namespaceClose}");
    }

    static QString defaultHeaderFile()
    {
        return QStringLiteral("#pragma once\n");
    }

    /// A standalone source file has no known header to include, so its default text is empty.
    static QString defaultSourceFile()
    {
        return {};
    }

    // --- Effective text ------------------------------------------------------------------

    /**
     * @brief The template text in effect for @p key: the user's override, or the built-in default.
     * @details An empty stored value means "no override"; the built-in text is used. Clearing a
     *          template in the preferences therefore restores the default, it does not create a
     *          deliberately empty template.
     */
    static QString text(const QString& key)
    {
        const QString stored = QcwSettings::get().value(key).toString();
        return stored.isEmpty() ? defaultText(key) : stored;
    }

    /// Replaces the template under @p key; an empty @p text removes the override.
    static void setText(const QString& key, const QString& text)
    {
        QSettings settings = QcwSettings::get();
        if (text.isEmpty())
        {
            settings.remove(key);
        }
        else
        {
            settings.setValue(key, text);
        }
    }

    /// The built-in text of the template stored under @p key; empty for an unknown key.
    static QString defaultText(const QString& key)
    {
        if (key == ClassHeaderKey)
        {
            return defaultClassHeader();
        }
        if (key == ClassSourceKey)
        {
            return defaultClassSource();
        }
        if (key == HeaderFileKey)
        {
            return defaultHeaderFile();
        }
        if (key == SourceFileKey)
        {
            return defaultSourceFile();
        }
        return {};
    }
};

QT_END_NAMESPACE
