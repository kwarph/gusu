// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// The CMake adapter: configured executable paths, parallel/build arguments and the automatic
// cache invalidation that lets a generator/compiler change reconfigure in place.

#include "SuCppCMakeBuildSystem.h"

#include <QCoreApplication>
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

bool writeFile(const QString& path, const QByteArray& bytes)
{
    QDir {}.mkpath(QFileInfo { path }.absolutePath());
    QFile file { path };
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
    {
        return false;
    }
    return file.write(bytes) == bytes.size();
}
} // namespace

int main(int argc, char** argv)
{
    QCoreApplication app { argc, argv };

    SuCppCMakeBuildSystem adapter;
    check(adapter.buildSystemId() == QStringLiteral("cmake"), QStringLiteral("the adapter id is cmake"));
    const SuBuildSystemDescriptor descriptor = adapter.descriptor();
    check(descriptor.tools.size() == 3 && descriptor.tools.first().id == QStringLiteral("cmake") &&
              descriptor.tools.first().required,
          QStringLiteral("the descriptor declares the cmake tool"));
    check(descriptor.options.size() == 7, QStringLiteral("the descriptor declares its options"));

    // manageBuildFiles moved to the project tree (a per-project switch in GusuProject.ini);
    // configureAfterSave is still a build setting.
    bool manageBuildFiles = false;
    bool configureAfterSave = false;
    for (const SuBuildSettingField& field : descriptor.options)
    {
        if (field.key == QStringLiteral("manageBuildFiles"))
        {
            manageBuildFiles = true;
        }
        if (field.key == QStringLiteral("configureAfterSave"))
        {
            configureAfterSave = field.kind == SuBuildSettingKind::Boolean && field.defaultValue.toBool();
        }
    }
    check(!manageBuildFiles, QStringLiteral("manageBuildFiles is no longer a preferences option"));
    check(configureAfterSave, QStringLiteral("configureAfterSave is a boolean option that defaults to on"));

    QTemporaryDir directory;
    const QString buildDirectory = directory.path();
    const QString cachePath = buildDirectory + QStringLiteral("/CMakeCache.txt");

    SuBuildRequest request;
    request.projectDirectory = directory.path();
    request.configuration.buildDirectory = buildDirectory;

    check(!adapter.invalidateConfiguration(request, nullptr),
          QStringLiteral("without a cache there is nothing to invalidate"));

    check(writeFile(cachePath, QByteArray { "CMAKE_GENERATOR:INTERNAL=Unix Makefiles\n"
                                            "CMAKE_C_COMPILER:FILEPATH=/usr/bin/cc\n"
                                            "CMAKE_CXX_COMPILER:FILEPATH=/usr/bin/c++\n" }),
          QStringLiteral("the cache fixture is written"));
    QDir { buildDirectory }.mkpath(QStringLiteral("CMakeFiles"));

    request.configuration.options.insert(QStringLiteral("generator"), QStringLiteral("Unix Makefiles"));
    check(!adapter.invalidateConfiguration(request, nullptr), QStringLiteral("the same generator keeps the cache"));

    request.configuration.options.insert(QStringLiteral("generator"), QStringLiteral("Ninja"));
    QString reason;
    check(adapter.invalidateConfiguration(request, &reason),
          QStringLiteral("a generator change invalidates the cache"));
    check(!QFile::exists(cachePath) && !QDir { buildDirectory }.exists(QStringLiteral("CMakeFiles")),
          QStringLiteral("the cache and CMakeFiles are cleared"));
    check(reason.contains(QStringLiteral("generator")), QStringLiteral("the reason names the generator"));

    // Compiler changes use the same path.
    check(writeFile(cachePath, QByteArray { "CMAKE_GENERATOR:INTERNAL=Ninja\n"
                                            "CMAKE_CXX_COMPILER:FILEPATH=/usr/bin/c++\n" }),
          QStringLiteral("the compiler cache fixture is written"));
    request.configuration.options.insert(QStringLiteral("generator"), QStringLiteral("Ninja"));
    request.tools.insert(QStringLiteral("c++"), QStringLiteral("/opt/llvm/bin/clang++"));
    check(adapter.invalidateConfiguration(request, nullptr),
          QStringLiteral("a C++ compiler change invalidates the cache"));
    request.tools.remove(QStringLiteral("c++"));

    // Command shape: configured executables and the native tool for Ninja.
    SuBuildRequest configured;
    configured.projectDirectory = directory.path();
    configured.configuration.buildDirectory = buildDirectory;
    configured.configuration.options.insert(QStringLiteral("generator"), QStringLiteral("Ninja"));
    configured.configuration.parallelJobs = 8;
    configured.configuration.buildArguments = { QStringLiteral("--keep-going") };
    configured.tools.insert(QStringLiteral("cmake"), QStringLiteral("/opt/cmake/bin/cmake"));
    configured.tools.insert(QStringLiteral("ninja"), QStringLiteral("/opt/ninja/bin/ninja"));
    configured.tools.insert(QStringLiteral("cc"), QStringLiteral("/opt/cc"));
    configured.tools.insert(QStringLiteral("c++"), QStringLiteral("/opt/c++"));
    configured.toolchainOptions.insert(QStringLiteral("toolchainFile"), QStringLiteral("/opt/toolchain.cmake"));
    configured.toolchainOptions.insert(QStringLiteral("sysroot"), QStringLiteral("/opt/sysroot"));
    configured.toolchainOptions.insert(QStringLiteral("target"), QStringLiteral("aarch64-linux-gnu"));
    const QList<SuBuildCommand> configure = adapter.configureCommands(configured);
    check(configure.size() == 1 && configure.first().program == QStringLiteral("/opt/cmake/bin/cmake"),
          QStringLiteral("the configure command uses the configured cmake"));
    check(configure.first().arguments.contains(QStringLiteral("-G")) &&
              configure.first().arguments.contains(QStringLiteral("Ninja")),
          QStringLiteral("the configure command passes the generator"));
    check(configure.first().arguments.contains(QStringLiteral("-DCMAKE_MAKE_PROGRAM=/opt/ninja/bin/ninja")),
          QStringLiteral("the configure command points CMake at the configured ninja"));
    check(configure.first().arguments.contains(QStringLiteral("-DCMAKE_C_COMPILER:FILEPATH=/opt/cc")) &&
              configure.first().arguments.contains(QStringLiteral("-DCMAKE_CXX_COMPILER:FILEPATH=/opt/c++")),
          QStringLiteral("the configure command passes the toolchain compilers"));
    check(
        configure.first().arguments.contains(QStringLiteral("-DCMAKE_TOOLCHAIN_FILE:FILEPATH=/opt/toolchain.cmake")) &&
            configure.first().arguments.contains(QStringLiteral("-DCMAKE_SYSROOT=/opt/sysroot")) &&
            configure.first().arguments.contains(QStringLiteral("-DCMAKE_C_COMPILER_TARGET=aarch64-linux-gnu")),
        QStringLiteral("the configure command passes the toolchain options"));

    const QList<SuBuildCommand> build = adapter.buildCommands(configured);
    check(build.size() == 1 && build.first().program == QStringLiteral("/opt/cmake/bin/cmake"),
          QStringLiteral("the build command uses the configured cmake"));
    check(build.first().arguments.contains(QStringLiteral("--parallel")) &&
              build.first().arguments.contains(QStringLiteral("8")),
          QStringLiteral("the build command passes the parallel jobs"));
    check(build.first().arguments.contains(QStringLiteral("--")) &&
              build.first().arguments.contains(QStringLiteral("--keep-going")),
          QStringLiteral("the build command passes the extra arguments"));

    // A usable configuration needs the generator's entry point, not only a cache that a
    // partial (or no-op wrapper) configure left behind.
    QTemporaryDir configuredDirectory;
    check(configuredDirectory.isValid(), QStringLiteral("a temporary build directory is available"));
    SuBuildRequest configuredRequest;
    configuredRequest.configuration.buildDirectory = configuredDirectory.path();
    check(!adapter.isConfigured(configuredRequest), QStringLiteral("an empty build directory is not configured"));
    const QString configuredCache = configuredDirectory.filePath(QStringLiteral("CMakeCache.txt"));
    check(writeFile(configuredCache, QByteArray { "CMAKE_PROJECT_NAME:STATIC=demo\n"
                                                  "CMAKE_GENERATOR:INTERNAL=Unix Makefiles\n" }),
          QStringLiteral("the configured cache fixture is written"));
    check(!adapter.isConfigured(configuredRequest),
          QStringLiteral("a cache without the Makefile is not a usable configuration"));
    check(writeFile(configuredDirectory.filePath(QStringLiteral("Makefile")), QByteArray { "all:\n" }),
          QStringLiteral("the Makefile fixture is written"));
    check(adapter.isConfigured(configuredRequest),
          QStringLiteral("the cache with its Makefile is a usable configuration"));
    check(writeFile(configuredCache, QByteArray { "CMAKE_PROJECT_NAME:STATIC=demo\n"
                                                  "CMAKE_GENERATOR:INTERNAL=Ninja\n" }),
          QStringLiteral("the Ninja cache fixture is written"));
    check(!adapter.isConfigured(configuredRequest),
          QStringLiteral("a Ninja cache without build.ninja is not a usable configuration"));
    check(writeFile(configuredDirectory.filePath(QStringLiteral("build.ninja")), QByteArray {}),
          QStringLiteral("the build.ninja fixture is written"));
    check(adapter.isConfigured(configuredRequest),
          QStringLiteral("the Ninja cache with build.ninja is a usable configuration"));

    return failures == 0 ? 0 : 1;
}
