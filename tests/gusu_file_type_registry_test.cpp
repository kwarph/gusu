// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// SuFileTypeRegistry: suffix mapping, editor association and the default editor fallback.

#include "SuFileTypeRegistry.h"

#include <QCoreApplication>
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
} // namespace

int main(int argc, char** argv)
{
    QCoreApplication app { argc, argv };

    auto* registry = SuFileTypeRegistry::instance();
    check(registry != nullptr, QStringLiteral("the registry has a process-wide instance"));

    SuFileType cppType;
    cppType.id = QStringLiteral("cpp");
    cppType.name = QStringLiteral("C/C++ Source File");
    cppType.extensions = { QStringLiteral("c"), QStringLiteral("cc"), QStringLiteral("cpp"), QStringLiteral("h"),
                           QStringLiteral("hpp") };
    registry->registerFileType(cppType);
    registry->associateEditor(cppType.id, QStringLiteral("gusu.SuCppEditor"));

    check(registry->fileTypeForPath(QStringLiteral("/tmp/main.cpp")) == QStringLiteral("cpp"),
          QStringLiteral("a known suffix maps to its file type"));
    check(registry->fileTypeForPath(QStringLiteral("/tmp/Main.CPP")) == QStringLiteral("cpp"),
          QStringLiteral("suffix matching ignores case"));
    check(registry->editorForPath(QStringLiteral("/tmp/main.hpp")) == QStringLiteral("gusu.SuCppEditor"),
          QStringLiteral("an associated type maps to its editor"));

    check(registry->fileTypeForPath(QStringLiteral("/tmp/README")).isEmpty(),
          QStringLiteral("a file without a suffix has no file type"));
    check(registry->editorForPath(QStringLiteral("/tmp/README")).isEmpty(),
          QStringLiteral("without a default editor an unclaimed file maps to nothing"));

    registry->setDefaultEditor(QStringLiteral("gusu.SuGenericEditor"));
    check(registry->defaultEditor() == QStringLiteral("gusu.SuGenericEditor"),
          QStringLiteral("the default editor is stored"));
    check(registry->editorForPath(QStringLiteral("/tmp/README")) == QStringLiteral("gusu.SuGenericEditor"),
          QStringLiteral("an unclaimed file falls back to the default editor"));
    check(registry->editorForPath(QStringLiteral("/tmp/notes.txt")) == QStringLiteral("gusu.SuGenericEditor"),
          QStringLiteral("an unknown suffix falls back to the default editor"));

    SuFileType imageType;
    imageType.id = QStringLiteral("image-test");
    imageType.name = QStringLiteral("Image File");
    imageType.extensions = { QStringLiteral("png") };
    imageType.text = false;
    registry->registerFileType(imageType);
    registry->associateEditor(imageType.id, QStringLiteral("test.ImageViewer"));
    const QStringList textEditors = registry->textEditorTypes();
    check(textEditors.contains(QStringLiteral("gusu.SuCppEditor")) &&
              textEditors.contains(QStringLiteral("gusu.SuGenericEditor")) &&
              !textEditors.contains(QStringLiteral("test.ImageViewer")),
          QStringLiteral("Open With receives all text editors and excludes binary-only viewers"));

    // Re-registering a type replaces its suffixes instead of leaving stale ones behind.
    SuFileType narrowed;
    narrowed.id = QStringLiteral("cpp");
    narrowed.name = QStringLiteral("C/C++ Source File");
    narrowed.extensions = { QStringLiteral("cpp") };
    registry->registerFileType(narrowed);
    check(registry->fileTypeForPath(QStringLiteral("/tmp/main.h")).isEmpty(),
          QStringLiteral("re-registering a type drops its old suffixes"));
    check(registry->fileTypeForPath(QStringLiteral("/tmp/main.cpp")) == QStringLiteral("cpp"),
          QStringLiteral("re-registering a type keeps the new suffixes"));

    // --- Exact file names beat a suffix ----------------------------------------------------
    SuFileType cmakeType;
    cmakeType.id = QStringLiteral("cmake");
    cmakeType.name = QStringLiteral("CMake File");
    cmakeType.extensions = { QStringLiteral("cmake"), QStringLiteral("cmake.in") };
    cmakeType.fileNames = { QStringLiteral("CMakeLists.txt") };
    registry->registerFileType(cmakeType);
    registry->associateEditor(cmakeType.id, QStringLiteral("gusu.SuCmakeEditor"));

    check(registry->fileTypeForPath(QStringLiteral("/tmp/project/CMakeLists.txt")) == QStringLiteral("cmake"),
          QStringLiteral("an exact file name wins over the suffix it shares with other files"));
    check(registry->editorForPath(QStringLiteral("/tmp/project/CMakeLists.txt")) == QStringLiteral("gusu.SuCmakeEditor"),
          QStringLiteral("an exact-name claim maps to its editor"));
    check(registry->fileTypeForPath(QStringLiteral("/tmp/project/cmake/modules/Foo.cmake")) == QStringLiteral("cmake"),
          QStringLiteral("a plain suffix still claims its files"));
    check(registry->fileTypeForPath(QStringLiteral("/tmp/project/notes.txt")) == QStringLiteral(""), 
          QStringLiteral("an unrelated .txt file is not claimed by an exact-name type"));
    check(registry->fileTypeForPath(QStringLiteral("/tmp/project/cmakelists.txt")).isEmpty(),
          QStringLiteral("an exact-name claim is case-sensitive"));
    check(registry->fileTypeForPath(QStringLiteral("/tmp/project/gusuConfig.cmake.in")) ==
              QStringLiteral("cmake"),
          QStringLiteral("a registered compound suffix claims its templates"));
    check(registry->fileTypeForPath(QStringLiteral("/tmp/project/GusuConfig.CMAKE.IN")) ==
              QStringLiteral("cmake"),
          QStringLiteral("compound suffix matching ignores case"));
    check(registry->fileTypeForPath(QStringLiteral("/tmp/project/notes.txt.in")).isEmpty(),
          QStringLiteral("an unregistered compound suffix is not claimed"));

    // A shorter suffix registered by another type must not steal a longer compound suffix.
    SuFileType inType;
    inType.id = QStringLiteral("configure-input");
    inType.name = QStringLiteral("Configure Input");
    inType.extensions = { QStringLiteral("in") };
    registry->registerFileType(inType);
    check(registry->fileTypeForPath(QStringLiteral("/tmp/project/gusuConfig.cmake.in")) ==
              QStringLiteral("cmake"),
          QStringLiteral("the longest registered suffix wins over a shorter one"));
    check(registry->fileTypeForPath(QStringLiteral("/tmp/project/settings.in")) ==
              QStringLiteral("configure-input"),
          QStringLiteral("a file with only the shorter suffix uses its own type"));

    // Re-registering drops the old exact names too.
    SuFileType cmakeNarrowed;
    cmakeNarrowed.id = cmakeType.id;
    cmakeNarrowed.name = cmakeType.name;
    cmakeNarrowed.extensions = { QStringLiteral("cmake") };
    registry->registerFileType(cmakeNarrowed);
    check(registry->fileTypeForPath(QStringLiteral("/tmp/project/CMakeLists.txt")).isEmpty(),
          QStringLiteral("re-registering a type drops its old file names"));
    check(registry->fileTypeForPath(QStringLiteral("/tmp/project/Foo.cmake")) == QStringLiteral("cmake"),
          QStringLiteral("re-registering a type keeps its new suffixes"));
    check(registry->fileTypeForPath(QStringLiteral("/tmp/project/gusuConfig.cmake.in")) ==
              QStringLiteral("configure-input"),
          QStringLiteral("re-registering a type drops its old compound suffixes"));

    // --- Content probes for extension-less files ------------------------------------------
    QTemporaryDir directory;
    check(directory.isValid(), QStringLiteral("the content-probe fixture directory exists"));
    const auto write = [](const QString& path, const QByteArray& bytes)
    {
        QFile file { path };
        return file.open(QIODevice::WriteOnly | QIODevice::Truncate) && file.write(bytes) == bytes.size();
    };

    const QString headerPath = directory.path() + QStringLiteral("/header");
    check(write(headerPath, QByteArray { "HIGH LOW ground\n" }), QStringLiteral("the probed fixture is written"));

    SuFileType highProbe;
    highProbe.id = QStringLiteral("probe-high");
    highProbe.name = QStringLiteral("High Probe");
    highProbe.contentScore = [](const QString&, const QByteArray& head)
    {
        return head.contains("HIGH") ? 9 : 0;
    };
    SuFileType lowProbe;
    lowProbe.id = QStringLiteral("probe-low");
    lowProbe.name = QStringLiteral("Low Probe");
    lowProbe.contentScore = [](const QString&, const QByteArray& head)
    {
        return head.contains("LOW") ? 4 : 0;
    };
    registry->registerFileType(highProbe);
    registry->registerFileType(lowProbe);
    registry->associateEditor(highProbe.id, QStringLiteral("test.HighEditor"));

    check(registry->fileTypeForPath(headerPath) == QStringLiteral("probe-high"),
          QStringLiteral("the highest-scoring content probe claims an extension-less file"));
    check(registry->editorForPath(headerPath) == QStringLiteral("test.HighEditor"),
          QStringLiteral("a probed file type maps to its editor"));

    const QString lowerPath = directory.path() + QStringLiteral("/lower");
    check(write(lowerPath, QByteArray { "LOW\n" }), QStringLiteral("the second fixture is written"));
    check(registry->fileTypeForPath(lowerPath) == QStringLiteral("probe-low"),
          QStringLiteral("a lower score still claims a file no stronger probe wants"));

    const QString plainPath = directory.path() + QStringLiteral("/plain");
    check(write(plainPath, QByteArray { "ordinary text\n" }), QStringLiteral("the plain fixture is written"));
    check(registry->fileTypeForPath(plainPath).isEmpty(),
          QStringLiteral("an extension-less file no probe claims stays untyped"));

    const QString suffixedPath = directory.path() + QStringLiteral("/notes.txt");
    check(write(suffixedPath, QByteArray { "HIGH\n" }), QStringLiteral("the suffixed fixture is written"));
    check(registry->fileTypeForPath(suffixedPath).isEmpty(),
          QStringLiteral("content probes never run for a file that has a suffix"));

    // Re-registering replaces the probe as well; the lower-scoring type claims it again.
    SuFileType withoutProbe;
    withoutProbe.id = highProbe.id;
    withoutProbe.name = highProbe.name;
    registry->registerFileType(withoutProbe);
    check(registry->fileTypeForPath(headerPath) == QStringLiteral("probe-low"),
          QStringLiteral("re-registering a type drops its old content probe"));

    return failures == 0 ? 0 : 1;
}
