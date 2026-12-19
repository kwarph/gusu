// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// SuCppOutlineMetadata: access specifiers (class/struct defaults and sections) and macros.

#include "SuCppOutlineMetadata.h"

#include "SuCppTreeSitter.h"
#include "SuSyntaxTree.h"

#include <QCoreApplication>
#include <QTextStream>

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
} // namespace

int main(int argc, char** argv)
{
    QCoreApplication app { argc, argv };
    QCoreApplication::setApplicationName(QStringLiteral("gusu-cpp-outline-metadata-test"));

    const QString source = QStringLiteral("#define MAX_VALUE 10\n"
                                          "class Widget {\n"
                                          "    int defaultHidden;\n"
                                          "public:\n"
                                          "    void show();\n"
                                          "private:\n"
                                          "    int hidden;\n"
                                          "protected:\n"
                                          "    int guarded;\n"
                                          "};\n"
                                          "struct Plain {\n"
                                          "    int shown;\n"
                                          "private:\n"
                                          "    int secret;\n"
                                          "};\n"
                                          "void freeFunction();\n");

    SuCppOutlineMetadata metadata { source };
    check(metadata.isAvailable(), QStringLiteral("the C++ metadata tree is available"));
    check(metadata.macros().size() == 1 && metadata.macros().first().name == QStringLiteral("MAX_VALUE"),
          QStringLiteral("the preprocessor definition is collected"));
    check(metadata.macros().first().position == source.indexOf(QStringLiteral("MAX_VALUE")),
          QStringLiteral("the macro position points at its name"));

    const auto accessAt = [&metadata, &source](const QString& name)
    {
        return metadata.accessAt(source.indexOf(name));
    };
    check(accessAt(QStringLiteral("defaultHidden")) == SuCppOutlineAccess::Private,
          QStringLiteral("a class member before an access specifier defaults to private"));
    check(accessAt(QStringLiteral("show")) == SuCppOutlineAccess::Public,
          QStringLiteral("a public section member is public"));
    check(accessAt(QStringLiteral("hidden")) == SuCppOutlineAccess::Private,
          QStringLiteral("a private section member is private"));
    check(accessAt(QStringLiteral("guarded")) == SuCppOutlineAccess::Protected,
          QStringLiteral("a protected section member is protected"));
    check(accessAt(QStringLiteral("shown")) == SuCppOutlineAccess::Public,
          QStringLiteral("a struct member defaults to public"));
    check(accessAt(QStringLiteral("secret")) == SuCppOutlineAccess::Private,
          QStringLiteral("a struct private section is private"));
    check(accessAt(QStringLiteral("freeFunction")) == SuCppOutlineAccess::Unknown,
          QStringLiteral("a namespace-level function has no class access"));

    // A namespace macro can make tree-sitter place the class inside an ERROR node. The
    // class-scope overload scans braces instead and must still find the access sections.
    const QString macroSource = QStringLiteral("QT_BEGIN_NAMESPACE\n"
                                               "struct MacroFixture\n"
                                               "{\n"
                                               "public:\n"
                                               "    void show();\n"
                                               "private:\n"
                                               "    int hidden;\n"
                                               "protected:\n"
                                               "    int guarded;\n"
                                               "};\n"
                                               "QT_END_NAMESPACE\n");
    SuCppOutlineMetadata macroMetadata { macroSource };
    check(macroMetadata.isAvailable(), QStringLiteral("the macro-wrapped source parses"));
    const int macroClass = macroSource.indexOf(QStringLiteral("struct MacroFixture"));
    check(macroMetadata.accessAt(macroSource.indexOf(QStringLiteral("show")), macroClass, 23) ==
              SuCppOutlineAccess::Public,
          QStringLiteral("a scoped scan finds a public member after a namespace macro"));
    check(macroMetadata.accessAt(macroSource.indexOf(QStringLiteral("hidden")), macroClass, 23) ==
              SuCppOutlineAccess::Private,
          QStringLiteral("a scoped scan finds a private member after a namespace macro"));
    check(macroMetadata.accessAt(macroSource.indexOf(QStringLiteral("guarded")), macroClass, 23) ==
              SuCppOutlineAccess::Protected,
          QStringLiteral("a scoped scan finds a protected member after a namespace macro"));

    const QString classSource = QStringLiteral("class Defaults\n"
                                               "{\n"
                                               "    int hidden;\n"
                                               "public:\n"
                                               "    int shown;\n"
                                               "};\n");
    SuCppOutlineMetadata classMetadata { classSource };
    const int classStart = classSource.indexOf(QStringLiteral("class Defaults"));
    check(classMetadata.accessAt(classSource.indexOf(QStringLiteral("hidden")), classStart, 5) ==
              SuCppOutlineAccess::Private,
          QStringLiteral("a class defaults to private in the scoped scan"));
    check(classMetadata.accessAt(classSource.indexOf(QStringLiteral("shown")), classStart, 5) ==
              SuCppOutlineAccess::Public,
          QStringLiteral("a class public section is public in the scoped scan"));

    const auto classNamed = [](const QList<SuCppOutlineClass>& classes, const QString& name)
    {
        for (const SuCppOutlineClass& info : classes)
        {
            if (info.name == name)
            {
                return info;
            }
        }
        return SuCppOutlineClass {};
    };
    check(!metadata.classes().isEmpty(), QStringLiteral("class declarations are collected"));
    const SuCppOutlineClass widget = classNamed(metadata.classes(), QStringLiteral("Widget"));
    check(widget.start >= 0, QStringLiteral("the Widget declaration is collected"));
    check(metadata.accessForMember(widget, QStringLiteral("show")) == SuCppOutlineAccess::Public,
          QStringLiteral("member lookup finds a public member"));
    check(metadata.accessForMember(widget, QStringLiteral("hidden")) == SuCppOutlineAccess::Private,
          QStringLiteral("member lookup finds a private member"));
    check(metadata.accessForMember(widget, QStringLiteral("guarded")) == SuCppOutlineAccess::Protected,
          QStringLiteral("member lookup finds a protected member"));
    const SuCppOutlineClass macroFixture = classNamed(macroMetadata.classes(), QStringLiteral("MacroFixture"));
    check(macroFixture.start >= 0 &&
              macroMetadata.accessForMember(macroFixture, QStringLiteral("hidden")) == SuCppOutlineAccess::Private,
          QStringLiteral("member lookup works after a namespace macro"));

    const QString fingerprint = metadata.fingerprint();
    check(fingerprint.contains(QStringLiteral("MAX_VALUE")),
          QStringLiteral("the metadata fingerprint includes macro names"));
    check(!fingerprint.isEmpty(), QStringLiteral("the metadata fingerprint is non-empty"));

    // The current document borrows its editor's session tree; the answers must be identical to
    // the metadata that parsed the text itself.
    SuSyntaxTree sharedTree { suCppTreeSitterLanguage().language() };
    check(sharedTree.reset(source), QStringLiteral("the explicit tree parses the same source"));
    const SuCppOutlineMetadata borrowed { &sharedTree, source };
    check(borrowed.isAvailable(), QStringLiteral("the borrowed-tree metadata is available"));
    check(borrowed.text() == source, QStringLiteral("the borrowed-tree metadata keeps the text"));
    check(borrowed.macros().size() == metadata.macros().size() &&
              borrowed.macros().first().name == metadata.macros().first().name,
          QStringLiteral("the borrowed tree collects the same macros"));
    check(classNamed(borrowed.classes(), QStringLiteral("Widget")).start == widget.start,
          QStringLiteral("the borrowed tree collects the same class"));
    check(borrowed.accessForMember(widget, QStringLiteral("hidden")) == SuCppOutlineAccess::Private,
          QStringLiteral("the borrowed tree answers member access the same way"));

    SuCppOutlineMetadata noTree { static_cast<const SuSyntaxTree*>(nullptr), source };
    check(!noTree.isAvailable(), QStringLiteral("a null borrowed tree is unavailable"));

    return failures == 0 ? 0 : 1;
}
