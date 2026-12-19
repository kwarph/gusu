// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// The Meson adapter: command shapes, build-type/toolchain mapping, cache invalidation, and the
// introspection files that replace CMake's File API/CTest metadata.

#include "SuCppMesonBuildSystem.h"
#include "SuMesonOutputParser.h"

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

bool writeExecutable(const QString& path, const QByteArray& bytes)
{
    if (!writeFile(path, bytes))
    {
        return false;
    }
    return QFile::setPermissions(path, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner |
                                           QFileDevice::ReadGroup | QFileDevice::ExeGroup | QFileDevice::ReadOther |
                                           QFileDevice::ExeOther);
}

QString joined(const QStringList& values)
{
    return values.join(QLatin1Char(' '));
}

bool containsArgument(const QList<SuBuildCommand>& commands, const QString& argument)
{
    return !commands.isEmpty() && commands.first().arguments.contains(argument);
}

bool containsSequence(const QStringList& values, const QStringList& sequence)
{
    if (sequence.isEmpty() || sequence.size() > values.size())
    {
        return false;
    }
    for (int start = 0; start + sequence.size() <= values.size(); ++start)
    {
        if (values.mid(start, sequence.size()) == sequence)
        {
            return true;
        }
    }
    return false;
}

} // namespace

int main(int argc, char** argv)
{
    QCoreApplication app { argc, argv };

    SuCppMesonBuildSystem adapter;
    check(adapter.buildSystemId() == QStringLiteral("meson"), QStringLiteral("the adapter id is meson"));

    const SuBuildSystemDescriptor descriptor = adapter.descriptor();
    check(descriptor.id == QStringLiteral("meson") && descriptor.hasConfigureStep,
          QStringLiteral("the descriptor is Meson with a configure step"));
    check(descriptor.tools.size() == 2 && descriptor.tools.first().id == QStringLiteral("meson") &&
              descriptor.tools.first().required && !descriptor.tools.at(1).required,
          QStringLiteral("meson is required and ninja is optional"));
    check(descriptor.options.size() == 10, QStringLiteral("the descriptor declares its options"));

    SuCompilerEntry entry;
    entry.cCompiler = QStringLiteral("/usr/bin/clang");
    entry.cxxCompiler = QStringLiteral("/usr/bin/clang++");
    entry.sysroot = QStringLiteral("/opt/sysroot");
    entry.targetTriple = QStringLiteral("aarch64-linux-gnu");
    const QStringList preview = descriptor.toolchainPreview ? descriptor.toolchainPreview(entry) : QStringList {};
    check(preview.contains(QStringLiteral("CC=/usr/bin/clang")) &&
              preview.contains(QStringLiteral("CXX=/usr/bin/clang++")) &&
              preview.join(QLatin1Char('\n')).contains(QStringLiteral("--sysroot=/opt/sysroot")),
          QStringLiteral("the toolchain preview shows CC/CXX and flags"));

    QTemporaryDir directory;
    const QString projectDirectory = directory.path();
    const QString buildDirectory = QDir { projectDirectory }.filePath(QStringLiteral("build/debug"));
    const QString infoDirectory = QDir { buildDirectory }.filePath(QStringLiteral("meson-info"));
    const QString privateDirectory = QDir { buildDirectory }.filePath(QStringLiteral("meson-private"));

    SuBuildRequest request;
    request.projectName = QStringLiteral("mesonapp");
    request.projectDirectory = projectDirectory;
    request.configuration.id = QStringLiteral("debug");
    request.configuration.displayName = QStringLiteral("Debug");
    request.configuration.buildType = QStringLiteral("Debug");
    request.configuration.buildDirectory = buildDirectory;

    check(!adapter.isConfigured(request), QStringLiteral("an empty build directory is not configured"));

    check(writeFile(QDir { privateDirectory }.filePath(QStringLiteral("coredata.dat")), QByteArray { "core" }),
          QStringLiteral("the Meson coredata fixture is written"));
    check(adapter.isConfigured(request), QStringLiteral("meson-private/coredata.dat marks a configured tree"));

    QList<SuBuildCommand> configure = adapter.configureCommands(request);
    check(configure.size() == 1 && configure.first().program == QStringLiteral("meson"),
          QStringLiteral("configure uses meson"));
    check(containsArgument(configure, QStringLiteral("--reconfigure")),
          QStringLiteral("an existing build directory is reconfigured"));
    check(containsSequence(configure.first().arguments, { QStringLiteral("--buildtype"), QStringLiteral("debug") }),
          QStringLiteral("Debug maps to buildtype debug"));
    check(configure.first().arguments.contains(buildDirectory) &&
              configure.first().arguments.contains(projectDirectory),
          QStringLiteral("configure names the build and source directories"));

    QDir { buildDirectory }.removeRecursively();
    QDir {}.mkpath(buildDirectory);
    request.configuration.buildType = QStringLiteral("RelWithDebInfo");
    request.configuration.options.insert(QStringLiteral("backend"), QStringLiteral("ninja"));
    request.configuration.options.insert(QStringLiteral("defaultLibrary"), QStringLiteral("static"));
    request.configuration.options.insert(QStringLiteral("werror"), true);
    request.configuration.options.insert(QStringLiteral("wrapMode"), QStringLiteral("nodownload"));
    request.configuration.options.insert(QStringLiteral("nativeFile"), QStringLiteral("native.ini"));
    request.configuration.options.insert(QStringLiteral("crossFile"), QStringLiteral("cross.ini"));
    request.configuration.options.insert(QStringLiteral("configureArguments"),
                                         QStringList { QStringLiteral("--fatal-meson-warnings") });

    configure = adapter.configureCommands(request);
    check(!containsArgument(configure, QStringLiteral("--reconfigure")),
          QStringLiteral("a fresh setup does not reconfigure"));
    check(containsSequence(configure.first().arguments,
                           { QStringLiteral("--buildtype"), QStringLiteral("debugoptimized") }),
          QStringLiteral("RelWithDebInfo maps to buildtype debugoptimized"));
    check(containsSequence(configure.first().arguments, { QStringLiteral("--backend"), QStringLiteral("ninja") }),
          QStringLiteral("the backend option is passed on a fresh setup"));
    check(containsSequence(configure.first().arguments,
                           { QStringLiteral("--default-library"), QStringLiteral("static") }),
          QStringLiteral("the default library option is passed"));
    check(containsArgument(configure, QStringLiteral("--werror")), QStringLiteral("werror is passed"));
    check(
        containsSequence(configure.first().arguments, { QStringLiteral("--wrap-mode"), QStringLiteral("nodownload") }),
        QStringLiteral("the wrap mode is passed"));
    check(containsSequence(configure.first().arguments,
                           { QStringLiteral("--native-file"), QStringLiteral("native.ini") }),
          QStringLiteral("the native file is passed"));
    check(
        containsSequence(configure.first().arguments, { QStringLiteral("--cross-file"), QStringLiteral("cross.ini") }),
        QStringLiteral("the cross file is passed"));
    check(configure.first().arguments.contains(QStringLiteral("--fatal-meson-warnings")),
          QStringLiteral("extra configure arguments are appended last"));

    request.tools.insert(QStringLiteral("meson"), QStringLiteral("/opt/meson/bin/meson"));
    request.tools.insert(QStringLiteral("cc"), QStringLiteral("/opt/llvm/bin/clang"));
    request.tools.insert(QStringLiteral("c++"), QStringLiteral("/opt/llvm/bin/clang++"));
    request.toolchainOptions.insert(QStringLiteral("sysroot"), QStringLiteral("/opt/sysroot"));
    request.toolchainOptions.insert(QStringLiteral("target"), QStringLiteral("aarch64-linux-gnu"));
    request.configuration.environment.insert(QStringLiteral("CUSTOM"), QStringLiteral("1"));

    configure = adapter.configureCommands(request);
    check(configure.first().program == QStringLiteral("/opt/meson/bin/meson"),
          QStringLiteral("configure uses the configured meson path"));
    check(configure.first().environment.value(QStringLiteral("CC")) == QStringLiteral("/opt/llvm/bin/clang") &&
              configure.first().environment.value(QStringLiteral("CXX")) == QStringLiteral("/opt/llvm/bin/clang++"),
          QStringLiteral("the toolchain fills CC and CXX"));
    check(configure.first()
                  .environment.value(QStringLiteral("CFLAGS"))
                  .contains(QStringLiteral("--sysroot=/opt/sysroot")) &&
              configure.first()
                  .environment.value(QStringLiteral("CXXFLAGS"))
                  .contains(QStringLiteral("--target=aarch64-linux-gnu")),
          QStringLiteral("sysroot and target become compiler flags"));
    check(configure.first().environment.value(QStringLiteral("CUSTOM")) == QStringLiteral("1"),
          QStringLiteral("the configured environment is preserved"));

    request.configuration.targets = { QStringLiteral("app") };
    request.configuration.parallelJobs = 4;
    request.configuration.buildArguments = { QStringLiteral("-v") };
    const QList<SuBuildCommand> build = adapter.buildCommands(request);
    check(build.size() == 1 && build.first().program == QStringLiteral("/opt/meson/bin/meson"),
          QStringLiteral("build uses meson"));
    check(containsSequence(build.first().arguments,
                           { QStringLiteral("compile"), QStringLiteral("-C"), buildDirectory }) &&
              containsSequence(build.first().arguments, { QStringLiteral("--jobs"), QStringLiteral("4") }) &&
              build.first().arguments.contains(QStringLiteral("app")),
          QStringLiteral("build passes the build directory, jobs and targets"));
    check(build.first().arguments.last() == QStringLiteral("-v"),
          QStringLiteral("extra build arguments follow the targets"));

    const QList<SuBuildCommand> clean = adapter.cleanCommands(request);
    check(containsArgument(clean, QStringLiteral("--clean")), QStringLiteral("clean uses meson compile --clean"));
    const QList<SuBuildCommand> install = adapter.installCommands(request);
    check(containsSequence(install.first().arguments,
                           { QStringLiteral("install"), QStringLiteral("-C"), buildDirectory }) &&
              install.first().arguments.contains(QStringLiteral("--no-rebuild")),
          QStringLiteral("install does not rebuild"));

    // Compiler invalidation: a configured tree with a different compiler is removed. The
    // backend check is cleared so only the compiler change is in play.
    request.configuration.options.remove(QStringLiteral("backend"));
    check(writeFile(QDir { privateDirectory }.filePath(QStringLiteral("coredata.dat")), QByteArray { "core" }) &&
              writeFile(
                  QDir { infoDirectory }.filePath(QStringLiteral("intro-compilers.json")),
                  QByteArray { R"({"host":{"c":{"exelist":["/opt/old/cc"]},"cpp":{"exelist":["/opt/old/c++"]}}})" }),
          QStringLiteral("the compiler introspection fixture is written"));
    request.tools.insert(QStringLiteral("cc"), QStringLiteral("/opt/new/cc"));
    request.tools.insert(QStringLiteral("c++"), QStringLiteral("/opt/new/c++"));
    QString reason;
    check(adapter.invalidateConfiguration(request, &reason),
          QStringLiteral("a compiler change invalidates a configured Meson tree"));
    check(QDir { buildDirectory }.exists() &&
              !QFileInfo { QDir { privateDirectory }.filePath(QStringLiteral("coredata.dat")) }.exists() &&
              !QDir { infoDirectory }.exists() && reason.contains(QStringLiteral("C compiler")),
          QStringLiteral("only Meson's configuration state is cleared and the reason names the compiler"));

    // The same compiler keeps the build tree.
    QDir {}.mkpath(privateDirectory);
    check(writeFile(QDir { privateDirectory }.filePath(QStringLiteral("coredata.dat")), QByteArray { "core" }) &&
              writeFile(
                  QDir { infoDirectory }.filePath(QStringLiteral("intro-compilers.json")),
                  QByteArray { R"({"host":{"c":{"exelist":["/opt/new/cc"]},"cpp":{"exelist":["/opt/new/c++"]}}})" }),
          QStringLiteral("the matching compiler fixture is written"));
    check(!adapter.invalidateConfiguration(request, nullptr),
          QStringLiteral("an unchanged compiler keeps the Meson tree"));

    // Introspection metadata: executable targets, registered tests and target names.
    const QString executable = QDir { buildDirectory }.filePath(QStringLiteral("app"));
    check(writeExecutable(executable, QByteArray { "#!/bin/sh\n" }),
          QStringLiteral("the executable fixture is written"));
    check(writeFile(QDir { infoDirectory }.filePath(QStringLiteral("intro-targets.json")),
                    QStringLiteral(R"([
                        {"name":"app","type":"executable","filename":["%1"],"defined_in":"meson.build"},
                        {"name":"applib","type":"static library","filename":["%2"],"defined_in":"meson.build"}
                    ])")
                        .arg(executable, QDir { buildDirectory }.filePath(QStringLiteral("libapp.a")))
                        .toUtf8()) &&
              writeFile(QDir { infoDirectory }.filePath(QStringLiteral("intro-tests.json")), QStringLiteral(R"([
                            {"name":"app-test","cmd":["%1"]},
                            {"name":"app-help","cmd":["%1","--help"]}
                        ])")
                                                                                                 .arg(executable)
                                                                                                 .toUtf8()),
          QStringLiteral("the introspection fixtures are written"));

    const QList<SuBuildArtifact> artifacts = adapter.artifacts(request);
    check(artifacts.size() == 1 && artifacts.first().path == executable &&
              artifacts.first().targetName == QStringLiteral("app") &&
              artifacts.first().discovery == QStringLiteral("meson-introspect"),
          QStringLiteral("intro-targets maps to an executable artifact"));
    const QHash<QString, QStringList> tests = adapter.testExecutables(request);
    check(tests.size() == 1 &&
              tests.value(QFileInfo { executable }.canonicalFilePath()).contains(QStringLiteral("app-test")),
          QStringLiteral("a bare-command test marks its executable"));
    check(adapter.targets(request).size() == 2, QStringLiteral("intro-targets exposes target names"));

    // Diagnostics: build-file errors, pathless Meson errors and ordinary compiler output.
    SuMesonOutputParser parser { projectDirectory };
    QList<SuBuildDiagnostic> diagnostics = parser.consume(SuBuildStream::Stderr, SuBuildPhase::Configuring,
                                                          "meson.build:3:0: ERROR: Unknown variable \"foo\".\n");
    check(diagnostics.size() == 1 &&
              diagnostics.first().path == QDir { projectDirectory }.filePath(QStringLiteral("meson.build")) &&
              diagnostics.first().line == 3 && diagnostics.first().source == QStringLiteral("meson") &&
              diagnostics.first().severity == SuBuildSeverity::Error,
          QStringLiteral("Meson build-file errors are parsed with the meson source"));

    diagnostics =
        parser.consume(SuBuildStream::Stderr, SuBuildPhase::Configuring, "ERROR: Dependency \"foo\" not found\n");
    check(diagnostics.size() == 1 && diagnostics.first().path.isEmpty() &&
              diagnostics.first().source == QStringLiteral("meson") &&
              diagnostics.first().severity == SuBuildSeverity::Error,
          QStringLiteral("pathless Meson configure errors are parsed"));

    diagnostics =
        parser.consume(SuBuildStream::Stderr, SuBuildPhase::Building, "src/main.cpp:7:3: warning: unused variable\n");
    check(diagnostics.size() == 1 && diagnostics.first().source == QStringLiteral("compiler") &&
              diagnostics.first().severity == SuBuildSeverity::Warning,
          QStringLiteral("build-phase compiler output keeps the compiler source"));

    return failures == 0 ? 0 : 1;
}
