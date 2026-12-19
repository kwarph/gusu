// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// End-to-end artifact catalog with a real CMake configure/build and CTest registration.

#include "FakeBuildSystem.h"
#include "SuBuildServiceImpl.h"
#include "SuCmakeFileApi.h"
#include "SuCmakeTestRegistry.h"
#include "SuProjectManager.h"
#include "SuWorkspacePaths.h"
#include "TestProjectCreator.h"

#include <QCoreApplication>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTextStream>
#include <QTimer>
#include <QcwPluginManager.h>

#include <memory>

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

class CmakeProjectCreator : public TestProjectCreator
{
    Q_OBJECT
    Q_INTERFACES(SuProjectCreator)

public:
    QString type() const override
    {
        return QStringLiteral("gusu.CmakeArtifactTestProject");
    }

    QString buildSystemId() const override
    {
        return QStringLiteral("cmake");
    }
};

class CmakeTestBuildSystem : public FakeBuildSystem
{
    Q_OBJECT
    Q_INTERFACES(SuBuildSystem)

public:
    QString type() const override
    {
        return QStringLiteral("gusu.CmakeArtifactTestBuildSystem");
    }

    QString buildSystemId() const override
    {
        return QStringLiteral("cmake");
    }

    QList<SuBuildCommand> configureCommands(const SuBuildRequest& request) const override
    {
        SuBuildCommand command;
        command.program = QStringLiteral("cmake");
        command.arguments = { QStringLiteral("-S"), request.projectDirectory, QStringLiteral("-B"),
                              request.configuration.buildDirectory, QStringLiteral("-DCMAKE_BUILD_TYPE=Debug") };
        command.workingDirectory = request.projectDirectory;
        return { command };
    }

    QList<SuBuildCommand> buildCommands(const SuBuildRequest& request) const override
    {
        SuBuildCommand command;
        command.program = QStringLiteral("cmake");
        command.arguments = { QStringLiteral("--build"), request.configuration.buildDirectory };
        command.workingDirectory = request.projectDirectory;
        return { command };
    }

    bool prepareBuildDirectory(const SuBuildRequest& request, QString* error) override
    {
        return SuCmakeFileApi::writeQuery(request.configuration.buildDirectory, error);
    }

    QList<SuBuildArtifact> artifacts(const SuBuildRequest& request) const override
    {
        return SuCmakeFileApi::artifacts(request);
    }

    QHash<QString, QStringList> testExecutables(const SuBuildRequest& request) const override
    {
        return SuCmakeTestRegistry::testExecutables(request.configuration.buildDirectory);
    }
};

bool writeFile(const QString& path, const QByteArray& data)
{
    QDir {}.mkpath(QFileInfo { path }.absolutePath());
    QFile file { path };
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
    {
        return false;
    }
    return file.write(data) == data.size();
}

} // namespace

int main(int argc, char** argv)
{
    QCoreApplication app { argc, argv };
    QCoreApplication::setApplicationName(QStringLiteral("gusu-build-artifact-cmake-test"));
    QCoreApplication::setOrganizationName(QStringLiteral("gusu"));

    if (QStandardPaths::findExecutable(QStringLiteral("cmake")).isEmpty())
    {
        QTextStream { stdout } << "skipped: cmake is not available\n";
        return 0;
    }

    const QString workspaceName =
        QStringLiteral("build-artifact-cmake-test-%1").arg(QCoreApplication::applicationPid());
    QString error;
    check(SuWorkspacePaths::ensure(workspaceName, &error), QStringLiteral("workspace is created: %1").arg(error));

    CmakeProjectCreator creator;
    CmakeTestBuildSystem buildSystem;
    check(QcwPluginManager::instance()->registerPlugin(&creator), QStringLiteral("creator is registered"));
    check(QcwPluginManager::instance()->registerPlugin(&buildSystem),
          QStringLiteral("build system is registered"));
    check(SuProjectManager::instance()->initialize(workspaceName, &error),
          QStringLiteral("project manager initializes: %1").arg(error));

    QTemporaryDir temporary;
    const QString location = QDir { temporary.path() }.filePath(QStringLiteral("project"));
    check(QDir {}.mkpath(location), QStringLiteral("project directory is created"));
    check(writeFile(QDir { location }.filePath(QStringLiteral("CMakeLists.txt")),
                    QByteArrayLiteral("cmake_minimum_required(VERSION 3.20)\n"
                                      "project(artifact_sample CXX)\n"
                                      "enable_testing()\n"
                                      "add_executable(app main.cpp)\n"
                                      "add_executable(app_test test.cpp)\n"
                                      "add_test(NAME app_test COMMAND app_test)\n"
                                      "add_test(NAME app_help COMMAND app --help)\n")),
          QStringLiteral("CMakeLists.txt is written"));
    check(writeFile(QDir { location }.filePath(QStringLiteral("main.cpp")),
                    QByteArrayLiteral("int main() { return 0; }\n")),
          QStringLiteral("main.cpp is written"));
    check(writeFile(QDir { location }.filePath(QStringLiteral("test.cpp")),
                    QByteArrayLiteral("int main() { return 0; }\n")),
          QStringLiteral("test.cpp is written"));

    SuProject* project = creator.create(QStringLiteral("project"), location, &error);
    check(project != nullptr, QStringLiteral("project is created: %1").arg(error));
    if (!project)
    {
        return 1;
    }
    check(SuProjectManager::instance()->add(project).first, QStringLiteral("project is added"));

    SuBuildServiceImpl service;
    check(service.initialize(&error), QStringLiteral("service initializes: %1").arg(error));
    const SuBuildRequest request = service.requestForProject(QStringLiteral("project"), SuBuildAction::Build, &error);
    check(error.isEmpty(), QStringLiteral("build request resolves: %1").arg(error));

    bool buildFinished = false;
    bool artifactsReady = false;
    QList<SuBuildArtifact> artifacts;
    QEventLoop loop;
    QTimer::singleShot(30000, &loop, &QEventLoop::quit);
    QObject::connect(&service, &SuBuildService::finished, [&](const SuBuildResult& result)
    {
        check(result.success, QStringLiteral("cmake build succeeds: %1").arg(result.message));
        buildFinished = true;
        if (artifactsReady)
        {
            loop.quit();
        }
    });
    QObject::connect(&service, &SuBuildService::artifactsChanged,
                     [&](const QString& projectName, const QList<SuBuildArtifact>& value)
    {
        if (projectName == QStringLiteral("project") && !value.isEmpty())
        {
            artifacts = value;
            artifactsReady = true;
            if (buildFinished)
            {
                loop.quit();
            }
        }
    });

    check(service.build(request, &error), QStringLiteral("cmake build starts: %1").arg(error));
    loop.exec();

    check(buildFinished, QStringLiteral("cmake build finished"));
    check(artifactsReady, QStringLiteral("artifact refresh finished"));
    bool sawApp = false;
    bool sawTest = false;
    for (const SuBuildArtifact& artifact : artifacts)
    {
        if (artifact.targetName == QStringLiteral("app") && artifact.kind == SuBuildArtifactKind::Executable &&
            !artifact.isTest)
        {
            sawApp = true;
        }
        if (artifact.targetName == QStringLiteral("app_test") && artifact.kind == SuBuildArtifactKind::Executable &&
            artifact.isTest && artifact.testNames.contains(QStringLiteral("app_test")))
        {
            sawTest = true;
        }
    }
    check(sawApp, QStringLiteral("application artifact is collected"));
    check(sawTest, QStringLiteral("CTest test artifact is marked"));
    check(QFileInfo { QDir { request.configuration.buildDirectory }.filePath(QStringLiteral("CMakeCache.txt")) }.isFile(),
          QStringLiteral("build directory is configured"));

    SuProjectManager::instance()->remove(QStringLiteral("project"), false);
    QcwPluginManager::instance()->removePlugin(QStringLiteral("gusu.CmakeArtifactTestBuildSystem"));
    QcwPluginManager::instance()->removePlugin(QStringLiteral("gusu.CmakeArtifactTestProject"));
    QDir { temporary.path() }.removeRecursively();
    QDir { SuWorkspacePaths::pathFor(workspaceName) }.removeRecursively();

    if (failures == 0)
    {
        QTextStream { stdout } << "passed\n";
    }
    return failures == 0 ? 0 : 1;
}

#include "gusu_build_artifact_cmake_test.moc"
