// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuCppNewFile.h"

#include "SuCppFileNaming.h"
#include "SuFileHeader.h"
#include "SuTextTemplate.h"

#include <QCoreApplication>
#include <QDate>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QRegularExpression>
#include <QSet>
#include <QStringList>

#include <utility>

QT_BEGIN_NAMESPACE

namespace
{
QString contextText(const char* text)
{
    return QCoreApplication::translate("SuCppNewFile", text);
}

/// C and C++ keywords; a class may not be named like one.
bool isKeyword(const QString& name)
{
    static const QSet<QString> keywords {
        QStringLiteral("alignas"),
        QStringLiteral("alignof"),
        QStringLiteral("and"),
        QStringLiteral("and_eq"),
        QStringLiteral("asm"),
        QStringLiteral("auto"),
        QStringLiteral("bitand"),
        QStringLiteral("bitor"),
        QStringLiteral("bool"),
        QStringLiteral("break"),
        QStringLiteral("case"),
        QStringLiteral("catch"),
        QStringLiteral("char"),
        QStringLiteral("char8_t"),
        QStringLiteral("char16_t"),
        QStringLiteral("char32_t"),
        QStringLiteral("class"),
        QStringLiteral("co_await"),
        QStringLiteral("co_return"),
        QStringLiteral("co_yield"),
        QStringLiteral("compl"),
        QStringLiteral("concept"),
        QStringLiteral("const"),
        QStringLiteral("consteval"),
        QStringLiteral("constexpr"),
        QStringLiteral("constinit"),
        QStringLiteral("const_cast"),
        QStringLiteral("continue"),
        QStringLiteral("decltype"),
        QStringLiteral("default"),
        QStringLiteral("delete"),
        QStringLiteral("do"),
        QStringLiteral("double"),
        QStringLiteral("dynamic_cast"),
        QStringLiteral("else"),
        QStringLiteral("enum"),
        QStringLiteral("explicit"),
        QStringLiteral("export"),
        QStringLiteral("extern"),
        QStringLiteral("false"),
        QStringLiteral("float"),
        QStringLiteral("for"),
        QStringLiteral("friend"),
        QStringLiteral("goto"),
        QStringLiteral("if"),
        QStringLiteral("inline"),
        QStringLiteral("int"),
        QStringLiteral("long"),
        QStringLiteral("mutable"),
        QStringLiteral("namespace"),
        QStringLiteral("new"),
        QStringLiteral("noexcept"),
        QStringLiteral("not"),
        QStringLiteral("not_eq"),
        QStringLiteral("nullptr"),
        QStringLiteral("operator"),
        QStringLiteral("or"),
        QStringLiteral("or_eq"),
        QStringLiteral("private"),
        QStringLiteral("protected"),
        QStringLiteral("public"),
        QStringLiteral("register"),
        QStringLiteral("reinterpret_cast"),
        QStringLiteral("requires"),
        QStringLiteral("restrict"),
        QStringLiteral("return"),
        QStringLiteral("short"),
        QStringLiteral("signed"),
        QStringLiteral("sizeof"),
        QStringLiteral("static"),
        QStringLiteral("static_assert"),
        QStringLiteral("static_cast"),
        QStringLiteral("struct"),
        QStringLiteral("switch"),
        QStringLiteral("template"),
        QStringLiteral("this"),
        QStringLiteral("thread_local"),
        QStringLiteral("throw"),
        QStringLiteral("true"),
        QStringLiteral("try"),
        QStringLiteral("typedef"),
        QStringLiteral("typeid"),
        QStringLiteral("typename"),
        QStringLiteral("union"),
        QStringLiteral("unsigned"),
        QStringLiteral("using"),
        QStringLiteral("virtual"),
        QStringLiteral("void"),
        QStringLiteral("volatile"),
        QStringLiteral("wchar_t"),
        QStringLiteral("while"),
        QStringLiteral("xor"),
        QStringLiteral("xor_eq"),
    };
    return keywords.contains(name);
}

const QStringList& headerSuffixes()
{
    static const QStringList suffixes { QStringLiteral(".h"), QStringLiteral(".hpp"), QStringLiteral(".hh"),
                                        QStringLiteral(".hxx"), QStringLiteral(".h++") };
    return suffixes;
}

const QStringList& sourceSuffixes()
{
    static const QStringList suffixes { QStringLiteral(".c"), QStringLiteral(".cc"), QStringLiteral(".cpp"),
                                        QStringLiteral(".cxx"), QStringLiteral(".c++") };
    return suffixes;
}

/// @p name without a known header/source suffix, or @p name when it has none.
QString stemOf(const QString& name, const QStringList& suffixes)
{
    for (const QString& suffix : suffixes)
    {
        if (name.endsWith(suffix, Qt::CaseInsensitive))
        {
            return name.left(name.size() - suffix.size());
        }
    }
    return name;
}
} // namespace

bool SuCppNewFile::isValidClassName(const QString& name)
{
    static const QRegularExpression identifier { QStringLiteral("^[A-Za-z_][A-Za-z0-9_]*$") };
    return !name.isEmpty() && identifier.match(name).hasMatch() && !isKeyword(name);
}

bool SuCppNewFile::isValidFileStem(const QString& name)
{
    if (name.isEmpty() || name != name.trimmed() || name.contains(QLatin1Char('.')) ||
        name.contains(QLatin1Char('/')) || name.contains(QLatin1Char('\\')) || name.contains(QLatin1Char(':')))
    {
        return false;
    }

    for (const QChar character : name)
    {
        if (character.isSpace() || character.category() == QChar::Other_Control)
        {
            return false;
        }
    }
    return true;
}

QString SuCppNewFile::guardFor(const QString& fileName)
{
    QString guard;
    guard.reserve(fileName.size() + 1);
    for (const QChar character : fileName)
    {
        if ((character >= QLatin1Char('a') && character <= QLatin1Char('z')) ||
            (character >= QLatin1Char('A') && character <= QLatin1Char('Z')) ||
            (character >= QLatin1Char('0') && character <= QLatin1Char('9')))
        {
            guard += character.toUpper();
        }
        else if (!guard.endsWith(QLatin1Char('_')))
        {
            guard += QLatin1Char('_');
        }
    }

    // A macro name may not start with an underscore followed by an upper-case letter; prefixing
    // every leading underscore keeps the guard legal whatever the file is called.
    if (guard.startsWith(QLatin1Char('_')))
    {
        guard.prepend(QLatin1Char('X'));
    }
    return guard;
}

QStringList SuCppNewFile::fileNames(Kind kind, const QString& name)
{
    const QString style = SuCppFileNaming::style();

    switch (kind)
    {
    case Kind::Class:
    {
        if (!isValidClassName(name))
        {
            return {};
        }
        const QString stem = SuCppFileNaming::styledStem(name, style);
        return { stem + SuCppFileNaming::headerSuffix(), stem + SuCppFileNaming::sourceSuffix() };
    }
    case Kind::Header:
    {
        // A typed suffix is kept, so "Foo.hpp" stays a .hpp; a bare stem is styled and gets
        // the configured header suffix.
        if (isValidFileStem(name))
        {
            return { SuCppFileNaming::styledStem(name, style) + SuCppFileNaming::headerSuffix() };
        }
        return isValidFileStem(stemOf(name, headerSuffixes())) ? QStringList { name } : QStringList {};
    }
    case Kind::Source:
    {
        if (isValidFileStem(name))
        {
            return { SuCppFileNaming::styledStem(name, style) + SuCppFileNaming::sourceSuffix() };
        }
        return isValidFileStem(stemOf(name, sourceSuffixes())) ? QStringList { name } : QStringList {};
    }
    }

    return {};
}

SuCppNewFile::Outcome SuCppNewFile::create(Kind kind,
                                           const QString& directoryPath,
                                           const QString& name,
                                           const QString& namespaceName,
                                           const QString& projectName)
{
    Outcome outcome;

    const QDir directory { directoryPath };
    if (!directory.exists())
    {
        outcome.error = contextText("The target directory does not exist.");
        return outcome;
    }

    const QStringList names = fileNames(kind, name);
    if (names.isEmpty())
    {
        outcome.error = kind == Kind::Class ? contextText("Enter a valid C++ class name.") :
                                              contextText("Enter a valid file name without a path separator.");
        return outcome;
    }

    // Refuse to overwrite: the dialog asks for a name, not for permission to lose a file.
    for (const QString& fileName : names)
    {
        if (QFileInfo::exists(directory.filePath(fileName)))
        {
            outcome.error =
                QCoreApplication::translate("SuCppNewFile", "A file named %1 already exists.").arg(fileName);
            return outcome;
        }
    }

    // The class name is never styled: "MyClass" can produce my_class.cpp while the
    // declaration still says MyClass. Header/Source templates see the file stem instead.
    const QString templateName =
        kind == Kind::Class ? name : QFileInfo { names.first() }.completeBaseName();
    const QString namespaceText = namespaceName.trimmed();

    QHash<QString, QString> values;
    values.insert(SuCppTemplates::Name, templateName);
    values.insert(SuCppTemplates::Namespace, namespaceText);
    values.insert(SuCppTemplates::NamespaceOpen,
                  namespaceText.isEmpty() ? QString {} : QStringLiteral("namespace %1 {\n").arg(namespaceText));
    values.insert(SuCppTemplates::NamespaceClose,
                  namespaceText.isEmpty() ? QString {} : QStringLiteral("} // namespace %1\n").arg(namespaceText));
    values.insert(SuCppTemplates::Year, QString::number(QDate::currentDate().year()));
    values.insert(SuCppTemplates::User, qEnvironmentVariable("USER"));
    values.insert(SuCppTemplates::Project, projectName);

    for (int index = 0; index < names.size(); ++index)
    {
        const QString fileName = names.at(index);
        const QString path = directory.filePath(fileName);
        values.insert(SuCppTemplates::Guard, guardFor(fileName));

        // The class pair uses the declaration template for the header and the definition
        // template for the source; a single file uses the template of its kind.
        QString templateKey;
        if (kind == Kind::Class)
        {
            templateKey =
                index == 0 ? QString(SuCppTemplates::ClassHeaderKey) : QString(SuCppTemplates::ClassSourceKey);
        }
        else if (kind == Kind::Header)
        {
            templateKey = QString(SuCppTemplates::HeaderFileKey);
        }
        else
        {
            templateKey = QString(SuCppTemplates::SourceFileKey);
        }

        const QString text = SuFileHeader::prepend(SuTextTemplate::expand(SuCppTemplates::text(templateKey), values),
                                                   projectName, fileName);

        QFile file { path };
        // NewOnly makes the "do not overwrite" rule atomic instead of a check-then-write race.
        if (!file.open(QIODevice::WriteOnly | QIODevice::NewOnly) || file.write(text.toUtf8()) < 0)
        {
            const QString reason = file.errorString();
            file.close();
            for (const QString& created : std::as_const(outcome.paths))
            {
                QFile::remove(created);
            }
            outcome.paths.clear();
            outcome.error = QCoreApplication::translate("SuCppNewFile", "Could not write %1: %2").arg(fileName, reason);
            return outcome;
        }
        file.close();
        outcome.paths.append(path);
    }

    return outcome;
}

QT_END_NAMESPACE
