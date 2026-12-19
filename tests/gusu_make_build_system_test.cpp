// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// The plain-Make adapter: working-directory choice, command shapes, best-effort Makefile
// targets/artifacts, toolchain environment and GNU make diagnostics.

#include "SuCppMakeBuildSystem.h"
#include "SuMakeOutputParser.h"
#include "SuMakefile.h"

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

    SuCppMakeBuildSystem adapter;
    check(adapter.buildSystemId() == QStringLiteral("make"), QStringLiteral("the adapter id is make"));

    const SuBuildSystemDescriptor descriptor = adapter.descriptor();
    check(descriptor.id == QStringLiteral("make") && !descriptor.hasConfigureStep,
          QStringLiteral("Make has no configure step"));
    check(descriptor.tools.size() == 2 && descriptor.tools.first().id == QStringLiteral("make") &&
              descriptor.tools.first().required &&
              descriptor.tools.first().executableNames.contains(QStringLiteral("gmake")) &&
              descriptor.tools.at(1).id == QStringLiteral("bear") && !descriptor.tools.at(1).required,
          QStringLiteral("make is required, gmake is accepted and Bear is optional"));
    check(descriptor.options.size() == 7, QStringLiteral("the descriptor declares its options"));
    bool exportCompileCommands = false;
    bool exportDefaultsOff = false;
    for (const SuBuildSettingField& field : descriptor.options)
    {
        if (field.key == QStringLiteral("exportCompileCommands"))
        {
            exportCompileCommands = field.kind == SuBuildSettingKind::Boolean;
            exportDefaultsOff = !field.defaultValue.toBool();
        }
    }
    check(exportCompileCommands && exportDefaultsOff,
          QStringLiteral("compile_commands.json generation is an opt-in boolean"));
    check(adapter.defaultBuildDirectory(QStringLiteral("/tmp/makeproject"), QStringLiteral("release")) ==
              QDir { QStringLiteral("/tmp/makeproject") }.absolutePath(),
          QStringLiteral("a hand-written project defaults to the project directory"));

    SuCompilerEntry entry;
    entry.cCompiler = QStringLiteral("/usr/bin/gcc");
    entry.cxxCompiler = QStringLiteral("/usr/bin/g++");
    const QStringList preview = descriptor.toolchainPreview ? descriptor.toolchainPreview(entry) : QStringList {};
    check(preview.contains(QStringLiteral("CC=/usr/bin/gcc")) && preview.contains(QStringLiteral("CXX=/usr/bin/g++")),
          QStringLiteral("the toolchain preview shows CC/CXX"));

    QTemporaryDir directory;
    const QString projectDirectory = directory.path();
    const QString buildDirectory = QDir { projectDirectory }.filePath(QStringLiteral("build/debug"));
    QDir {}.mkpath(QDir { projectDirectory }.filePath(QStringLiteral("build/release")));
    check(writeFile(QDir { projectDirectory }.filePath(QStringLiteral("build/release/Makefile")),
                    QByteArray { "all:\n\t@true\n" }),
          QStringLiteral("the release configuration Makefile fixture is written"));
    check(adapter.defaultBuildDirectory(projectDirectory, QStringLiteral("release")) ==
              QDir { projectDirectory }.filePath(QStringLiteral("build/release")),
          QStringLiteral("an existing build/<configuration>/Makefile selects that directory"));

    const QByteArray makefile { "CXX ?= c++\n"
                                "CXXFLAGS ?= -std=c++17\n"
                                "TARGET := makeapp\n"
                                "SOURCES := main.cpp\n"
                                "OBJECTS := $(SOURCES:.cpp=.o)\n"
                                "\n"
                                "all: $(TARGET)\n"
                                "\n"
                                "$(TARGET): $(OBJECTS)\n"
                                "\t$(CXX) $(CXXFLAGS) -o $@ $^\n"
                                "\n"
                                "%.o: %.cpp\n"
                                "\t$(CXX) $(CXXFLAGS) -c -o $@ $<\n"
                                "\n"
                                "clean:\n"
                                "\t$(RM) $(OBJECTS) $(TARGET)\n"
                                "\n"
                                "install:\n"
                                "\tinstall -m755 $(TARGET) /usr/local/bin/\n"
                                "\n"
                                ".PHONY: all clean install\n" };
    const QString makefilePath = QDir { projectDirectory }.filePath(QStringLiteral("Makefile"));
    check(writeFile(makefilePath, makefile), QStringLiteral("the Makefile fixture is written"));

    SuBuildRequest request;
    request.projectName = QStringLiteral("makeapp");
    request.projectDirectory = projectDirectory;
    request.configuration.id = QStringLiteral("debug");
    request.configuration.displayName = QStringLiteral("Debug");
    request.configuration.buildType = QStringLiteral("Debug");
    request.configuration.buildDirectory = buildDirectory;

    check(adapter.isConfigured(request), QStringLiteral("a project-root Makefile marks the project configured"));
    check(adapter.configureCommands(request).isEmpty(), QStringLiteral("Make has no configure commands"));

    QList<SuBuildCommand> build = adapter.buildCommands(request);
    check(build.size() == 1 && build.first().program == QStringLiteral("make"), QStringLiteral("build uses make"));
    check(build.first().workingDirectory == projectDirectory,
          QStringLiteral("a source-tree Makefile builds in the project directory"));
    check(build.first().arguments == QStringList { QStringLiteral("BUILD_TYPE=Debug") },
          QStringLiteral("the default build passes the configuration build type"));

    request.configuration.parallelJobs = 2;
    request.configuration.targets = { QStringLiteral("all") };
    request.configuration.buildArguments = { QStringLiteral("-k") };
    build = adapter.buildCommands(request);
    check(containsSequence(build.first().arguments, { QStringLiteral("-j"), QStringLiteral("2") }) &&
              build.first().arguments.contains(QStringLiteral("all")) &&
              build.first().arguments.last() == QStringLiteral("-k"),
          QStringLiteral("build passes jobs, targets and extra arguments"));

    request.configuration.options.insert(QStringLiteral("buildTypeVariable"), QStringLiteral("MODE"));
    build = adapter.buildCommands(request);
    check(build.first().arguments.contains(QStringLiteral("MODE=Debug")),
          QStringLiteral("the build-type variable name is configurable"));
    request.configuration.options.insert(QStringLiteral("buildTypeVariable"), QString());
    build = adapter.buildCommands(request);
    check(!build.first().arguments.contains(QStringLiteral("MODE=Debug")) &&
              !build.first().arguments.contains(QStringLiteral("BUILD_TYPE=Debug")),
          QStringLiteral("an empty build-type variable disables the assignment"));
    request.configuration.options.remove(QStringLiteral("buildTypeVariable"));
    request.configuration.buildType.clear();
    build = adapter.buildCommands(request);
    check(!build.first().arguments.contains(QStringLiteral("BUILD_TYPE=Debug")),
          QStringLiteral("no assignment is passed without a build type"));
    request.configuration.buildType = QStringLiteral("Debug");

    const QList<SuBuildCommand> clean = adapter.cleanCommands(request);
    check(clean.size() == 1 && clean.first().arguments.contains(QStringLiteral("clean")),
          QStringLiteral("clean runs the clean target"));
    const QList<SuBuildCommand> install = adapter.installCommands(request);
    check(install.size() == 1 && install.first().arguments.contains(QStringLiteral("install")),
          QStringLiteral("install runs the install target"));

    // A configured Makefile path becomes -f, and an out-of-tree Makefile moves the working
    // directory to the build directory.
    const QByteArray altMakefile { "TARGET := altapp\nall: $(TARGET)\n\t@true\nclean:\n\t@true\n" };
    check(writeFile(QDir { projectDirectory }.filePath(QStringLiteral("alt.mk")), altMakefile),
          QStringLiteral("the alternate Makefile fixture is written"));
    request.configuration.options.insert(QStringLiteral("makefile"), QStringLiteral("alt.mk"));
    build = adapter.buildCommands(request);
    check(containsSequence(build.first().arguments,
                           { QStringLiteral("-f"), QDir { projectDirectory }.filePath(QStringLiteral("alt.mk")) }),
          QStringLiteral("a configured Makefile is passed with -f"));
    check(adapter.cleanCommands(request).first().arguments.contains(QStringLiteral("clean")),
          QStringLiteral("clean uses the configured Makefile"));
    request.configuration.options.remove(QStringLiteral("makefile"));

    QDir {}.mkpath(buildDirectory);
    const QString outOfTreeMakefile = QDir { buildDirectory }.filePath(QStringLiteral("Makefile"));
    check(writeFile(outOfTreeMakefile, QByteArray { "all:\n\t@true\nclean:\n\t@true\n" }),
          QStringLiteral("the out-of-tree Makefile fixture is written"));
    build = adapter.buildCommands(request);
    check(build.first().workingDirectory == buildDirectory,
          QStringLiteral("a Makefile in the build directory wins over the project directory"));
    QDir { buildDirectory }.removeRecursively();

    // Toolchain environment: the compiler path and its flags are exported as CC/CXX, while an
    // explicit environment value wins.
    request.tools.insert(QStringLiteral("make"), QStringLiteral("/opt/make/bin/make"));
    request.tools.insert(QStringLiteral("cc"), QStringLiteral("/opt/llvm/bin/clang"));
    request.tools.insert(QStringLiteral("c++"), QStringLiteral("/opt/llvm/bin/clang++"));
    request.toolchainOptions.insert(QStringLiteral("sysroot"), QStringLiteral("/opt/sysroot"));
    request.toolchainOptions.insert(QStringLiteral("target"), QStringLiteral("aarch64-linux-gnu"));
    build = adapter.buildCommands(request);
    check(build.first().program == QStringLiteral("/opt/make/bin/make"),
          QStringLiteral("build uses the configured make path"));
    check(
        build.first().environment.value(QStringLiteral("CC")).contains(QStringLiteral("/opt/llvm/bin/clang")) &&
            build.first().environment.value(QStringLiteral("CC")).contains(QStringLiteral("--sysroot=/opt/sysroot")) &&
            build.first()
                .environment.value(QStringLiteral("CXX"))
                .contains(QStringLiteral("--target=aarch64-linux-gnu")),
        QStringLiteral("the toolchain becomes CC/CXX with flags"));

    request.configuration.environment.insert(QStringLiteral("CC"), QStringLiteral("custom-cc"));
    build = adapter.buildCommands(request);
    check(build.first().environment.value(QStringLiteral("CC")) == QStringLiteral("custom-cc"),
          QStringLiteral("an explicit CC environment value wins"));

    // Configure is a no-op by default and an explicit Bear-wrapped build when enabled.
    SuBuildRequest configureRequest = request;
    configureRequest.action = SuBuildAction::Configure;
    check(adapter.configureCommands(configureRequest).isEmpty(),
          QStringLiteral("Configure is a no-op while compile_commands generation is off"));

    configureRequest.configuration.options.insert(QStringLiteral("exportCompileCommands"), true);
    configureRequest.configuration.options.insert(QStringLiteral("bearArguments"),
                                                  QStringList { QStringLiteral("--append") });
    QString bearError;
    check(!adapter.validate(configureRequest, &bearError) && bearError.contains(QStringLiteral("Bear")),
          QStringLiteral("Configure rejects a missing Bear with an explanation"));
    check(adapter.configureCommands(configureRequest).first().program == QStringLiteral("bear"),
          QStringLiteral("the preview still names bear before the tool is resolved"));

    configureRequest.tools.insert(QStringLiteral("bear"), QStringLiteral("/opt/bear/bin/bear"));
    check(adapter.validate(configureRequest, &bearError) && bearError.isEmpty(),
          QStringLiteral("a resolved Bear validates"));
    const QList<SuBuildCommand> bearConfigure = adapter.configureCommands(configureRequest);
    check(bearConfigure.size() == 1 && bearConfigure.first().program == QStringLiteral("/opt/bear/bin/bear"),
          QStringLiteral("Configure uses the configured Bear"));
    check(containsSequence(bearConfigure.first().arguments,
                           { QStringLiteral("--append"), QStringLiteral("--"), QStringLiteral("/opt/make/bin/make"),
                             QStringLiteral("-j"), QStringLiteral("2"), QStringLiteral("BUILD_TYPE=Debug"),
                             QStringLiteral("all"), QStringLiteral("-k") }),
          QStringLiteral("Bear receives its arguments and the full make build command"));
    check(bearConfigure.first().workingDirectory == projectDirectory,
          QStringLiteral("Bear runs in the make working directory"));

    SuBuildRequest bearBuild = configureRequest;
    bearBuild.action = SuBuildAction::Build;
    check(adapter.configureCommands(bearBuild).isEmpty(), QStringLiteral("Build does not run Bear again"));

    // The Makefile reader: variables, targets, output candidates and the default goal.
    const SuMakefile parsed { makefilePath };
    check(parsed.isValid() && parsed.directory() == projectDirectory, QStringLiteral("the Makefile is readable"));
    check(parsed.hasTarget(QStringLiteral("all")) && parsed.hasTarget(QStringLiteral("clean")) &&
              parsed.hasTarget(QStringLiteral("install")),
          QStringLiteral("explicit rule targets are collected"));
    check(!parsed.hasTarget(QStringLiteral("$(TARGET)")) && !parsed.hasTarget(QStringLiteral("%.o")),
          QStringLiteral("variable and pattern targets are ignored"));
    check(parsed.defaultGoal() == QStringLiteral("all"),
          QStringLiteral("the first ordinary target is the default goal"));
    check(parsed.outputCandidates().contains(QStringLiteral("makeapp")),
          QStringLiteral("TARGET is resolved through its assignment"));
    check(!parsed.outputCandidates().contains(QStringLiteral("$(TARGET)")),
          QStringLiteral("unexpanded variables do not leak into output candidates"));

    // Artifacts: the target named by TARGET and a native executable in the project root.
    const QString executable = QDir { projectDirectory }.filePath(QStringLiteral("makeapp"));
    check(writeExecutable(executable, QByteArrayLiteral("\x7f"
                                                        "ELF")),
          QStringLiteral("the executable fixture is written"));
    const QList<SuBuildArtifact> artifacts = adapter.artifacts(request);
    check(artifacts.size() == 1 && artifacts.first().path == executable &&
              artifacts.first().targetName == QStringLiteral("makeapp") &&
              artifacts.first().discovery == QStringLiteral("makefile"),
          QStringLiteral("Makefile output candidates become executable artifacts"));
    check(adapter.testExecutables(request).isEmpty(), QStringLiteral("plain Make has no test metadata"));
    check(adapter.targets(request).size() == 3, QStringLiteral("Make targets are exposed for Build Target"));

    // Diagnostics: makefile errors, recipe failures and compiler output.
    SuMakeOutputParser parser { projectDirectory };
    QList<SuBuildDiagnostic> diagnostics =
        parser.consume(SuBuildStream::Stderr, SuBuildPhase::Building, "Makefile:4: *** missing separator.  Stop.\n");
    check(diagnostics.size() == 1 && diagnostics.first().path == makefilePath && diagnostics.first().line == 4 &&
              diagnostics.first().source == QStringLiteral("make") &&
              diagnostics.first().severity == SuBuildSeverity::Error,
          QStringLiteral("a Makefile syntax error is a make diagnostic"));

    diagnostics =
        parser.consume(SuBuildStream::Stderr, SuBuildPhase::Building, "make: *** [Makefile:4: all] Error 1\n");
    check(diagnostics.size() == 1 && diagnostics.first().path == makefilePath && diagnostics.first().line == 4 &&
              diagnostics.first().source == QStringLiteral("make") &&
              diagnostics.first().message.contains(QStringLiteral("all")),
          QStringLiteral("a failing recipe is a make diagnostic"));

    diagnostics = parser.consume(SuBuildStream::Stderr, SuBuildPhase::Building,
                                 "make: *** No rule to make target 'foo.o', needed by 'all'.  Stop.\n");
    check(diagnostics.size() == 1 && diagnostics.first().path.isEmpty() &&
              diagnostics.first().source == QStringLiteral("make"),
          QStringLiteral("a missing rule is a pathless make diagnostic"));

    diagnostics =
        parser.consume(SuBuildStream::Stderr, SuBuildPhase::Building, "src/main.cpp:7:3: warning: unused variable\n");
    check(diagnostics.size() == 1 && diagnostics.first().source == QStringLiteral("compiler") &&
              diagnostics.first().severity == SuBuildSeverity::Warning,
          QStringLiteral("compiler output keeps the compiler source"));

    // Configure exists only for the Bear-wrapped build; its compiler output is still compiler
    // output, not a "make" diagnostic.
    diagnostics =
        parser.consume(SuBuildStream::Stderr, SuBuildPhase::Configuring, "src/main.cpp:9:1: error: bear build error\n");
    check(diagnostics.size() == 1 && diagnostics.first().source == QStringLiteral("compiler") &&
              diagnostics.first().severity == SuBuildSeverity::Error,
          QStringLiteral("compiler output during a Bear Configure keeps the compiler source"));

    return failures == 0 ? 0 : 1;
}
