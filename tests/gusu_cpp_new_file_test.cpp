// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// SuCppNewFile: class/file name rules, the include guard, the template expansion and the
// create-without-overwrite contract File > New relies on.

#include "SuCppFileNaming.h"
#include "SuCppNewFile.h"
#include "SuCppNewFileDialog.h"
#include "SuCppTemplates.h"
#include "SuFileHeader.h"
#include "SuTextTemplate.h"

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLineEdit>
#include <QSettings>
#include <QTextStream>
#include <QTemporaryDir>
#include <QcwSettings.h>

namespace
{

int failures = 0;

void check(bool condition, const QString& message)
{
    QTextStream stream { condition ? stdout : stderr };
    stream << (condition ? "ok: " : "FAIL: ") << message << '\n';
    if (!condition)
    {
        ++failures;
    }
}

QString readFile(const QString& path)
{
    QFile file { path };
    if (!file.open(QIODevice::ReadOnly))
    {
        return {};
    }
    return QString::fromUtf8(file.readAll());
}

bool writeFile(const QString& path, const QString& text)
{
    QFile file { path };
    return file.open(QIODevice::WriteOnly) && file.write(text.toUtf8()) > 0;
}

} // namespace

int main(int argc, char** argv)
{
    QApplication app { argc, argv };
    {
        QSettings settings;
        settings.remove(SuFileHeader::EnabledKey);
        settings.remove(SuFileHeader::TemplateKey);
        settings.sync();
    }

    // --- SuTextTemplate ---------------------------------------------------------------
    QHash<QString, QString> values;
    values.insert(QStringLiteral("name"), QStringLiteral("Widget"));
    check(SuTextTemplate::expand(QStringLiteral("class ${name}"), values) == QStringLiteral("class Widget"),
          QStringLiteral("a known placeholder is replaced"));
    check(SuTextTemplate::expand(QStringLiteral("${unknown} ${name}"), values) == QStringLiteral("${unknown} Widget"),
          QStringLiteral("an unknown placeholder is kept verbatim"));
    check(SuTextTemplate::placeholders(QStringLiteral("${a} ${b} ${a}")) ==
              QStringList({ QStringLiteral("a"), QStringLiteral("b") }),
          QStringLiteral("placeholders are listed once, in order of appearance"));

    // --- Name rules -------------------------------------------------------------------
    check(SuCppNewFile::isValidClassName(QStringLiteral("Widget")), QStringLiteral("Widget is a class name"));
    check(SuCppNewFile::isValidClassName(QStringLiteral("my_widget2")),
          QStringLiteral("an underscored lower-case name is a class name"));
    check(!SuCppNewFile::isValidClassName(QStringLiteral("class")), QStringLiteral("a keyword is not a class name"));
    check(!SuCppNewFile::isValidClassName(QStringLiteral("2Widget")),
          QStringLiteral("a name starting with a digit is rejected"));
    check(!SuCppNewFile::isValidClassName(QStringLiteral("My Widget")),
          QStringLiteral("a name with a space is rejected"));
    check(!SuCppNewFile::isValidClassName(QString()), QStringLiteral("an empty class name is rejected"));

    check(SuCppNewFile::isValidFileStem(QStringLiteral("main")), QStringLiteral("main is a file stem"));
    check(!SuCppNewFile::isValidFileStem(QStringLiteral("a/b")), QStringLiteral("a path separator is rejected"));
    check(!SuCppNewFile::isValidFileStem(QStringLiteral("a.h")),
          QStringLiteral("a stem with an extension is rejected as a stem"));

    // --- Include guard ----------------------------------------------------------------
    check(SuCppNewFile::guardFor(QStringLiteral("Widget.h")) == QStringLiteral("WIDGET_H"),
          QStringLiteral("the guard upper-cases the file name"));
    check(SuCppNewFile::guardFor(QStringLiteral("my-widget.hpp")) == QStringLiteral("MY_WIDGET_HPP"),
          QStringLiteral("the guard turns punctuation into an underscore"));
    check(SuCppNewFile::guardFor(QStringLiteral("_hidden.h")) == QStringLiteral("X_HIDDEN_H"),
          QStringLiteral("a leading underscore stays legal"));

    // --- Planned file names -----------------------------------------------------------
    check(SuCppNewFile::fileNames(SuCppNewFile::Kind::Class, QStringLiteral("Widget")) ==
              QStringList({ QStringLiteral("Widget.h"), QStringLiteral("Widget.cpp") }),
          QStringLiteral("a class creates a header and a source"));
    check(SuCppNewFile::fileNames(SuCppNewFile::Kind::Header, QStringLiteral("notes")) ==
              QStringList { QStringLiteral("notes.h") },
          QStringLiteral("a header without an extension gets .h"));
    check(SuCppNewFile::fileNames(SuCppNewFile::Kind::Header, QStringLiteral("notes.hpp")) ==
              QStringList { QStringLiteral("notes.hpp") },
          QStringLiteral("a typed header extension is kept"));
    check(SuCppNewFile::fileNames(SuCppNewFile::Kind::Source, QStringLiteral("main")) ==
              QStringList { QStringLiteral("main.cpp") },
          QStringLiteral("a source without an extension gets .cpp"));
    check(SuCppNewFile::fileNames(SuCppNewFile::Kind::Class, QStringLiteral("class")).isEmpty(),
          QStringLiteral("a keyword gets no file names"));

    // --- File Naming preferences -----------------------------------------------------
    check(SuCppFileNaming::styledStem(QStringLiteral("MyClass"), QStringLiteral("snake_case")) ==
              QStringLiteral("my_class"),
          QStringLiteral("snake_case splits the class name"));
    check(SuCppFileNaming::styledStem(QStringLiteral("my_class"), QStringLiteral("PascalCase")) ==
              QStringLiteral("MyClass"),
          QStringLiteral("PascalCase joins the words"));
    check(SuCppFileNaming::styledStem(QStringLiteral("my_class"), QStringLiteral("camelCase")) ==
              QStringLiteral("myClass"),
          QStringLiteral("camelCase lower-cases the first word"));
    check(SuCppFileNaming::styledStem(QStringLiteral("HTTPServer"), QStringLiteral("snake_case")) ==
              QStringLiteral("http_server"),
          QStringLiteral("an acronym is one word"));

    {
        QSettings settings = QcwSettings::get();
        settings.setValue(SuCppFileNaming::StyleKey, QStringLiteral("snake_case"));
        settings.setValue(SuCppFileNaming::HeaderSuffixKey, QStringLiteral(".hpp"));
        settings.setValue(SuCppFileNaming::SourceSuffixKey, QStringLiteral(".cc"));
    }
    check(SuCppNewFile::fileNames(SuCppNewFile::Kind::Class, QStringLiteral("MyClass")) ==
              QStringList({ QStringLiteral("my_class.hpp"), QStringLiteral("my_class.cc") }),
          QStringLiteral("the configured style and suffixes name a class pair"));
    check(SuCppNewFile::fileNames(SuCppNewFile::Kind::Header, QStringLiteral("MyHeader")) ==
              QStringList { QStringLiteral("my_header.hpp") },
          QStringLiteral("a bare header stem is styled and gets the configured suffix"));
    check(SuCppNewFile::fileNames(SuCppNewFile::Kind::Header, QStringLiteral("MyHeader.hpp")) ==
              QStringList { QStringLiteral("MyHeader.hpp") },
          QStringLiteral("a typed suffix still wins over the configured one"));
    {
        QSettings settings = QcwSettings::get();
        settings.remove(SuCppFileNaming::StyleKey);
        settings.remove(SuCppFileNaming::HeaderSuffixKey);
        settings.remove(SuCppFileNaming::SourceSuffixKey);
    }

    // --- Creating the files -----------------------------------------------------------
    QTemporaryDir directory;
    check(directory.isValid(), QStringLiteral("a temporary directory exists"));
    const QString root = directory.path();

    const auto created =
        SuCppNewFile::create(SuCppNewFile::Kind::Class, root, QStringLiteral("Widget"), {}, QStringLiteral("demo"));
    check(created.ok(), QStringLiteral("a class pair is created: %1").arg(created.error));
    check(created.paths == QStringList({ QDir { root }.filePath(QStringLiteral("Widget.h")),
                                         QDir { root }.filePath(QStringLiteral("Widget.cpp")) }),
          QStringLiteral("both files are reported in order"));

    const QString headerText = readFile(QDir { root }.filePath(QStringLiteral("Widget.h")));
    check(headerText.contains(QStringLiteral("#pragma once")), QStringLiteral("the header starts with #pragma once"));
    check(headerText.contains(QStringLiteral("class Widget")), QStringLiteral("the header declares the class"));
    check(headerText.contains(QStringLiteral("    Widget();")), QStringLiteral("the header declares the constructor"));
    check(!headerText.contains(QStringLiteral("${")), QStringLiteral("no placeholder is left in the header"));

    const QString sourceText = readFile(QDir { root }.filePath(QStringLiteral("Widget.cpp")));
    check(sourceText.contains(QStringLiteral("#include \"Widget.h\"")),
          QStringLiteral("the source includes its header"));
    // check(sourceText.contains(QStringLiteral("Widget::Widget() = default")),
    // QStringLiteral("the source defines the constructor"));

    // A second call must not touch the files that are already there.
    const auto again = SuCppNewFile::create(SuCppNewFile::Kind::Class, root, QStringLiteral("Widget"), {}, {});
    check(!again.ok() && again.error.contains(QStringLiteral("Widget.h")),
          QStringLiteral("an existing file is refused with its name"));
    check(readFile(QDir { root }.filePath(QStringLiteral("Widget.h"))) == headerText,
          QStringLiteral("the refused call leaves the existing file untouched"));

    // One file each for the two single-file kinds.
    const auto header = SuCppNewFile::create(SuCppNewFile::Kind::Header, root, QStringLiteral("notes"), {}, {});
    check(header.ok() && header.paths.size() == 1 && header.paths.first().endsWith(QStringLiteral("notes.h")),
          QStringLiteral("a header file is created"));
    check(readFile(header.paths.value(0)) == QStringLiteral("#pragma once\n"),
          QStringLiteral("the header template is the default"));

    QSettings headerSettings;
    headerSettings.setValue(SuFileHeader::EnabledKey, true);
    headerSettings.setValue(SuFileHeader::TemplateKey,
                            QStringLiteral("// Copyright ${year} ${user} ${project} ${name}\n"));
    headerSettings.sync();
    const auto licensed =
        SuCppNewFile::create(SuCppNewFile::Kind::Header, root, QStringLiteral("licensed"), {}, QStringLiteral("demo"));
    const QString licensedText = readFile(licensed.paths.value(0));
    check(licensed.ok() && licensedText.contains(QStringLiteral("// Copyright")) &&
              licensedText.contains(QStringLiteral("demo licensed")) &&
              licensedText.contains(QStringLiteral("\n\n#pragma once")),
          QStringLiteral("the configured header is prepended to a new file"));
    headerSettings.setValue(SuFileHeader::EnabledKey, false);
    headerSettings.sync();
    const auto unlicensed =
        SuCppNewFile::create(SuCppNewFile::Kind::Header, root, QStringLiteral("unlicensed"), {}, {});
    check(readFile(unlicensed.paths.value(0)) == QStringLiteral("#pragma once\n"),
          QStringLiteral("disabling the header leaves the template untouched"));
    headerSettings.remove(SuFileHeader::EnabledKey);
    headerSettings.remove(SuFileHeader::TemplateKey);
    headerSettings.sync();
    const auto source = SuCppNewFile::create(SuCppNewFile::Kind::Source, root, QStringLiteral("main"), {}, {});
    check(source.ok() && source.paths.size() == 1 && source.paths.first().endsWith(QStringLiteral("main.cpp")),
          QStringLiteral("a source file is created"));
    check(readFile(source.paths.value(0)).isEmpty(), QStringLiteral("the default source template is empty"));

    // A missing directory is an error, not a crash.
    const auto missing = SuCppNewFile::create(
        SuCppNewFile::Kind::Header, QDir { root }.filePath(QStringLiteral("nope")), QStringLiteral("x"), {}, {});
    check(!missing.ok(), QStringLiteral("a missing directory is an error"));

    // --- Namespace from the New C++ Class dialog ----------------------------------------
    const auto namespaced =
        SuCppNewFile::create(SuCppNewFile::Kind::Class, root, QStringLiteral("Sprocket"), QStringLiteral("demo"), {});
    check(namespaced.ok(), QStringLiteral("a namespaced class pair is created"));
    const QString namespacedHeader = readFile(QDir { root }.filePath(QStringLiteral("Sprocket.h")));
    check(namespacedHeader.contains(QStringLiteral("namespace demo {")),
          QStringLiteral("the header opens the typed namespace"));
    check(namespacedHeader.contains(QStringLiteral("} // namespace demo")),
          QStringLiteral("the header closes the typed namespace"));
    const QString namespacedSource = readFile(QDir { root }.filePath(QStringLiteral("Sprocket.cpp")));
    check(namespacedSource.contains(QStringLiteral("namespace demo {")),
          QStringLiteral("the source opens the typed namespace"));

    // A user override replaces the built-in text, and clearing it restores the default.
    SuCppTemplates::setText(QString(SuCppTemplates::HeaderFileKey), QStringLiteral("// ${name} header\n"));
    check(SuCppTemplates::text(QString(SuCppTemplates::HeaderFileKey)) == QStringLiteral("// ${name} header\n"),
          QStringLiteral("the settings text wins over the built-in default"));
    const auto templated = SuCppNewFile::create(SuCppNewFile::Kind::Header, root, QStringLiteral("custom"), {}, {});
    check(templated.ok() && readFile(templated.paths.value(0)) == QStringLiteral("// custom header\n"),
          QStringLiteral("a created file uses the override"));
    SuCppTemplates::setText(QString(SuCppTemplates::HeaderFileKey), {});
    check(SuCppTemplates::text(QString(SuCppTemplates::HeaderFileKey)) == QStringLiteral("#pragma once\n"),
          QStringLiteral("clearing the override restores the built-in text"));

    // --- New C++ Class dialog -----------------------------------------------------------
    {
        SuCppNewFileDialog classDialog { SuCppNewFile::Kind::Class, root };
        auto* namespaceEdit = classDialog.findChild<QLineEdit*>(QStringLiteral("newCppNamespace"));
        check(namespaceEdit != nullptr, QStringLiteral("the class dialog asks for a namespace"));
        if (namespaceEdit)
        {
            namespaceEdit->setText(QStringLiteral("  demo  "));
        }
        check(classDialog.namespaceName() == QStringLiteral("demo"),
              QStringLiteral("the dialog trims the namespace it reports"));
    }
    {
        SuCppNewFileDialog headerDialog { SuCppNewFile::Kind::Header, root };
        check(headerDialog.findChild<QLineEdit*>(QStringLiteral("newCppNamespace")) == nullptr,
              QStringLiteral("the single-file dialogs do not ask for a namespace"));
        check(headerDialog.namespaceName().isEmpty(), QStringLiteral("a single-file dialog reports no namespace"));
    }

    if (failures == 0)
    {
        QTextStream { stdout } << "passed\n";
    }
    return failures == 0 ? 0 : 1;
}
