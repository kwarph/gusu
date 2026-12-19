// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// SuCppIncludeUpdater: renaming a header rewrites includes that resolve to it, keeps the rest
// of the include spelling and the file's BOM/newline convention, and ignores a same-named
// header that resolves locally.

#include "SuCppIncludeUpdater.h"

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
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

bool writeBytes(const QString& path, const QByteArray& bytes)
{
    QDir {}.mkpath(QFileInfo { path }.absolutePath());
    QFile file { path };
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
    {
        return false;
    }
    return file.write(bytes) == bytes.size();
}

QByteArray readBytes(const QString& path)
{
    QFile file { path };
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray {};
}

QString readText(const QString& path)
{
    return QString::fromUtf8(readBytes(path));
}
} // namespace

int main(int argc, char** argv)
{
    QApplication app { argc, argv };
    QCoreApplication::setApplicationName(QStringLiteral("gusu-cpp-include-updater-test"));

    QTemporaryDir directory;
    QTemporaryDir otherDirectory;
    if (!directory.isValid() || !otherDirectory.isValid())
    {
        QTextStream { stderr } << "FAIL: cannot create a temporary directory\n";
        return 1;
    }

    const QString root = directory.path();
    const QString oldHeader = root + QStringLiteral("/include/old.h");
    const QString newHeader = root + QStringLiteral("/include/new.h");
    check(writeBytes(oldHeader, QByteArray { "// header\n" }), QStringLiteral("the old header is written"));
    check(writeBytes(root + QStringLiteral("/src/a.cpp"),
                     QByteArray { "#include \"old.h\"\nint a;\n" }),
          QStringLiteral("the suffix-resolution fixture is written"));
    check(writeBytes(root + QStringLiteral("/src/b.cpp"),
                     QByteArray { "#include \"../include/old.h\"\nint b;\n" }),
          QStringLiteral("the relative-include fixture is written"));
    check(writeBytes(root + QStringLiteral("/src/c.cpp"),
                     QByteArray { "#include <include/old.h>\nint c;\n" }),
          QStringLiteral("the project-root include fixture is written"));
    check(writeBytes(root + QStringLiteral("/src/d.cpp"),
                     QByteArray { "#include \"unrelated.h\"\nint d;\n" }),
          QStringLiteral("the unrelated include fixture is written"));
    check(writeBytes(root + QStringLiteral("/src/local/old.h"), QByteArray { "// local\n" }),
          QStringLiteral("the same-named local header is written"));
    check(writeBytes(root + QStringLiteral("/src/local/use.cpp"),
                     QByteArray { "#include \"old.h\"\nint local;\n" }),
          QStringLiteral("the local-include fixture is written"));
    check(writeBytes(root + QStringLiteral("/src/e.cpp"),
                     QByteArray { "// #include \"old.h\"\n#include \"include/old.h\" // keep\nint e;\n" }),
          QStringLiteral("the comment/include fixture is written"));
    check(writeBytes(root + QStringLiteral("/src/f.cpp"),
                     QByteArray { "#   include   <include/old.h>\nint f;\n" }),
          QStringLiteral("the spaced-directive fixture is written"));
    const QByteArray crlfBytes = QByteArray::fromHex("efbbbf") + "#include \"old.h\"\r\nint crlf;\r\n";
    check(writeBytes(root + QStringLiteral("/src/crlf.cpp"), crlfBytes),
          QStringLiteral("the BOM/CRLF fixture is written"));
    check(writeBytes(root + QStringLiteral("/build/gen.cpp"),
                     QByteArray { "#include \"old.h\"\nint generated;\n" }),
          QStringLiteral("the excluded build fixture is written"));
    check(writeBytes(otherDirectory.path() + QStringLiteral("/old.h"), QByteArray { "// other\n" }),
          QStringLiteral("another opened project has a same-named header"));

    check(QFile::rename(oldHeader, newHeader), QStringLiteral("the header is renamed on disk"));
    const SuCppIncludeUpdateResult result = SuCppIncludeUpdater::rewriteHeader(
        { root, otherDirectory.path() }, { root + QStringLiteral("/build") }, oldHeader, newHeader);
    check(result.filesChanged == 6 && result.includesChanged == 6,
          QStringLiteral("six include directives are rewritten in six files"));
    check(result.failures.isEmpty(), QStringLiteral("the rewrite reports no failure"));
    check(readText(root + QStringLiteral("/src/a.cpp")) == QStringLiteral("#include \"new.h\"\nint a;\n"),
          QStringLiteral("a project-relative include keeps its prefix"));
    check(readText(root + QStringLiteral("/src/b.cpp")) ==
              QStringLiteral("#include \"../include/new.h\"\nint b;\n"),
          QStringLiteral("a file-relative include keeps its prefix"));
    check(readText(root + QStringLiteral("/src/c.cpp")) == QStringLiteral("#include <include/new.h>\nint c;\n"),
          QStringLiteral("an angle include keeps its delimiters"));
    check(readText(root + QStringLiteral("/src/d.cpp")) ==
              QStringLiteral("#include \"unrelated.h\"\nint d;\n"),
          QStringLiteral("an unrelated include is untouched"));
    check(readText(root + QStringLiteral("/src/local/use.cpp")) ==
              QStringLiteral("#include \"old.h\"\nint local;\n"),
          QStringLiteral("a same-named header that resolves locally is untouched"));
    check(readText(root + QStringLiteral("/src/e.cpp")) ==
              QStringLiteral("// #include \"old.h\"\n#include \"include/new.h\" // keep\nint e;\n"),
          QStringLiteral("a commented include is untouched and the trailing comment is kept"));
    check(readText(root + QStringLiteral("/src/f.cpp")) ==
              QStringLiteral("#   include   <include/new.h>\nint f;\n"),
          QStringLiteral("spacing before the directive is preserved"));
    check(readBytes(root + QStringLiteral("/src/crlf.cpp")) ==
              QByteArray::fromHex("efbbbf") + "#include \"new.h\"\r\nint crlf;\r\n",
          QStringLiteral("the BOM and CRLF are preserved"));
    check(readText(root + QStringLiteral("/build/gen.cpp")) ==
              QStringLiteral("#include \"old.h\"\nint generated;\n"),
          QStringLiteral("an excluded build directory is not scanned"));

    return failures == 0 ? 0 : 1;
}
