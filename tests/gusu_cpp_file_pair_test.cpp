// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// SuCppFilePair: Ctrl+Tab header/source counterpart lookup.

#include "SuCppFilePair.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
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

bool writeFile(const QString& path)
{
    QFile file { path };
    return file.open(QIODevice::WriteOnly) && file.write("int x;\n") > 0;
}
} // namespace

int main(int argc, char** argv)
{
    QCoreApplication app { argc, argv };

    QTemporaryDir directory;
    check(directory.isValid(), QStringLiteral("the temporary directory exists"));
    if (!directory.isValid())
    {
        return 1;
    }

    const QString project = directory.path();
    QDir {}.mkpath(project + QStringLiteral("/include"));
    QDir {}.mkpath(project + QStringLiteral("/src"));
    check(writeFile(project + QStringLiteral("/include/Widget.h")), QStringLiteral("the header is written"));
    check(writeFile(project + QStringLiteral("/src/Widget.cpp")), QStringLiteral("the source is written"));

    const QString header = project + QStringLiteral("/include/Widget.h");
    const QString source = project + QStringLiteral("/src/Widget.cpp");
    check(SuCppFilePair::counterpart(source) == QDir::cleanPath(header),
          QStringLiteral("a source finds its header in a sibling include directory"));
    check(SuCppFilePair::counterpart(header) == QDir::cleanPath(source),
          QStringLiteral("a header finds its source in a sibling src directory"));

    const QString sameDirHeader = project + QStringLiteral("/src/Widget.hpp");
    check(writeFile(sameDirHeader), QStringLiteral("the same-directory header is written"));
    check(SuCppFilePair::counterpart(source) == QDir::cleanPath(sameDirHeader),
          QStringLiteral("the same directory is preferred"));
    check(SuCppFilePair::counterpart(project + QStringLiteral("/src/Widget.c")).isEmpty(),
          QStringLiteral("a missing counterpart is empty"));

#ifndef Q_OS_WIN
    QTemporaryDir linkTarget;
    const QString linkedProject = directory.filePath(QStringLiteral("linked-project"));
    if (linkTarget.isValid() && QFile::link(linkTarget.path(), linkedProject))
    {
        QDir {}.mkpath(linkedProject + QStringLiteral("/include"));
        QDir {}.mkpath(linkedProject + QStringLiteral("/src"));
        check(writeFile(linkedProject + QStringLiteral("/include/Linked.h")),
              QStringLiteral("the linked header is written"));
        check(writeFile(linkedProject + QStringLiteral("/src/Linked.cpp")),
              QStringLiteral("the linked source is written"));
        check(SuCppFilePair::counterpart(linkedProject + QStringLiteral("/src/Linked.cpp")) ==
                  QDir::cleanPath(linkedProject + QStringLiteral("/include/Linked.h")),
              QStringLiteral("a symlinked project keeps the caller's path"));
    }
    else
    {
        QTextStream { stdout } << "skip: symbolic links are unavailable\n";
    }
#endif

    return failures == 0 ? 0 : 1;
}
