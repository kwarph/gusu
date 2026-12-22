// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// Build artifact catalog: configuration enumeration, async refresh and CTest marking.

#include "FakeBuildSystem.h"
#include "SuBuildServiceImpl.h"
#include "SuProjectManager.h"
#include "SuWorkspacePaths.h"
#include "TestProjectCreator.h"

#include <QCoreApplication>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QTextStream>
#include <QThread>
#include <QTimer>
#include <QcwPluginManager.h>

#include <atomic>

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

bool writeExecutable(const QString& path)
{
    QDir {}.mkpath(QFileInfo { path }.absolutePath());
    QFile file { path };
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
    {
        return false;
    }
    if (file.write(QByteArrayLiteral("\x7f"
                                     "ELF")) != 4)
    {
        return false;
    }
    file.close();
    return file.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner |
                               QFile::ReadGroup | QFile::ReadOther);
}

QString canonical(const QString& path)
{
    const QString value = QFileInfo { path }.canonicalFilePath();
    return value.isEmpty() ? QFileInfo { path }.absoluteFilePath() : value;
}

class ArtifactBuildSystem : public FakeBuildSystem
{
    Q_OBJECT
    Q_INTERFACES(SuBuildSystem)

public:
    mutable std::atomic<bool> artifactsRanOnWorker { false };
    mutable std::atomic<bool> testsRanOnWorker { false };

    QString type() const override
    {
        return QStringLiteral("gusu.ArtifactBuildSystem");
    }

    QList<SuBuildArtifact> artifacts(const SuBuildRequest& request) const override
    {
        artifactsRanOnWorker = QThread::currentThread() != QCoreApplication::instance()->thread();
        QList<SuBuildArtifact> result;
        const QDir directory { request.configuration.buildDirectory };
        const QStringList names { QStringLiteral("app"), QStringLiteral("app_test"), QStringLiteral("tool") };
        for (const QString& name : names)
        {
            const QString path = directory.filePath(QStringLiteral("bin/%1").arg(name));
            if (!QFileInfo { path }.isFile())
            {
                continue;
            }

            SuBuildArtifact artifact;
            artifact.projectName = request.projectName;
            artifact.targetName = name;
            artifact.path = path;
            artifact.configurationId = request.configuration.id;
            artifact.configurationLabel = request.configuration.displayName;
            artifact.buildType = request.configuration.buildType;
            artifact.buildDirectory = request.configuration.buildDirectory;
            artifact.kind = SuBuildArtifactKind::Executable;
            artifact.discovery = QStringLiteral("fake");
            result.append(artifact);
        }
        return result;
    }

    QHash<QString, QStringList> testExecutables(const SuBuildRequest& request) const override
    {
        testsRanOnWorker = QThread::currentThread() != QCoreApplication::instance()->thread();
        const QString path = QDir { request.configuration.buildDirectory }.filePath(QStringLiteral("bin/app_test"));
        if (!QFileInfo { path }.isFile())
        {
            return {};
        }
        return { { canonical(path), { QStringLiteral("app_test"), QStringLiteral("app_test_repeat") } } };
    }
};

} // namespace

int main(int argc, char** argv)
{
    QCoreApplication app { argc, argv };
    QCoreApplication::setApplicationName(QStringLiteral("gusu-build-artifact-test"));
    QCoreApplication::setOrganizationName(QStringLiteral("gusu"));
    QCoreApplication::setOrganizationDomain(QStringLiteral("gusu.dev"));

    const QString workspaceName =
        QStringLiteral("build-artifact-test-%1").arg(QCoreApplication::applicationPid());
    QString error;
    check(SuWorkspacePaths::ensure(workspaceName, &error), QStringLiteral("workspace is created: %1").arg(error));

    TestProjectCreator creator;
    ArtifactBuildSystem buildSystem;
    check(QcwPluginManager::instance()->registerPlugin(&creator), QStringLiteral("creator is registered"));
    check(QcwPluginManager::instance()->registerPlugin(&buildSystem),
          QStringLiteral("artifact build system is registered"));
    check(SuProjectManager::instance()->initialize(workspaceName, &error),
          QStringLiteral("project manager initializes: %1").arg(error));

    QTemporaryDir temporary;
    const QString location = QDir { temporary.path() }.filePath(QStringLiteral("project"));
    SuProject* project = creator.create(QStringLiteral("project"), location, &error);
    check(project != nullptr, QStringLiteral("project is created: %1").arg(error));
    if (!project)
    {
        return 1;
    }
    project->setSettingValue(QStringLiteral("build/activeConfiguration"), QStringLiteral("debug"));
    check(SuProjectManager::instance()->add(project).first, QStringLiteral("project is added"));

    const QString asanDirectory = QDir { location }.filePath(QStringLiteral("build/asan"));
    check(QDir {}.mkpath(asanDirectory), QStringLiteral("the custom build directory is created"));
    QFile asanMarker { QDir { asanDirectory }.filePath(QStringLiteral("CMakeCache.txt")) };
    check(asanMarker.open(QIODevice::WriteOnly | QIODevice::Truncate) &&
              asanMarker.write("CMAKE_BUILD_TYPE:STRING=Debug\n") > 0,
          QStringLiteral("the custom build directory looks configured"));
    asanMarker.close();

    const QString buildDirectory = QDir { location }.filePath(QStringLiteral("build/debug"));
    check(writeExecutable(QDir { buildDirectory }.filePath(QStringLiteral("bin/app"))),
          QStringLiteral("app is written"));
    check(writeExecutable(QDir { buildDirectory }.filePath(QStringLiteral("bin/app_test"))),
          QStringLiteral("test is written"));
    check(writeExecutable(QDir { buildDirectory }.filePath(QStringLiteral("bin/tool"))),
          QStringLiteral("tool is written"));

    SuBuildServiceImpl service;
    check(service.initialize(&error), QStringLiteral("service initializes: %1").arg(error));

    QStringList configurationIds;
    QStringList configurationLabels;
    for (const SuBuildConfiguration& configuration :
         service.configurationsForProject(QStringLiteral("project"), &error))
    {
        configurationIds.append(configuration.id);
        configurationLabels.append(configuration.displayName);
    }
    check(error.isEmpty(), QStringLiteral("configurations resolve: %1").arg(error));
    check(configurationIds.value(0) == QStringLiteral("debug"),
          QStringLiteral("active configuration is first"));
    check(configurationIds.contains(QStringLiteral("debug")) &&
              configurationIds.contains(QStringLiteral("release")),
          QStringLiteral("debug and release are enumerated"));
    check(configurationIds.contains(QStringLiteral("asan")),
          QStringLiteral("a configured custom build directory is enumerated"));
    QStringList uniqueLabels = configurationLabels;
    uniqueLabels.removeDuplicates();
    check(uniqueLabels.size() == configurationLabels.size(),
          QStringLiteral("every configuration has a distinct selector label"));
    check(configurationLabels.contains(QStringLiteral("Asan (Debug)")),
          QStringLiteral("a custom configuration keeps its id in the label"));
    check(service.artifactsForProject(QStringLiteral("project")).isEmpty(),
          QStringLiteral("the cache starts empty"));

    QList<SuBuildArtifact> snapshot;
    bool changed = false;
    QEventLoop loop;
    QTimer::singleShot(5000, &loop, &QEventLoop::quit);
    QObject::connect(&service, &SuBuildService::artifactsChanged, [&](const QString& projectName,
                                                                     const QList<SuBuildArtifact>& artifacts)
    {
        if (projectName == QStringLiteral("project"))
        {
            snapshot = artifacts;
            changed = true;
            loop.quit();
        }
    });
    service.refreshArtifacts(QStringLiteral("project"));
    loop.exec();

    check(changed, QStringLiteral("artifact refresh emits a snapshot"));
    check(snapshot.size() == 3, QStringLiteral("three executables are collected"));
    check(buildSystem.artifactsRanOnWorker, QStringLiteral("adapter artifact discovery runs on a worker thread"));
    check(buildSystem.testsRanOnWorker, QStringLiteral("adapter test discovery runs on a worker thread"));
    bool sawApp = false;
    bool sawTool = false;
    bool sawTest = false;
    for (const SuBuildArtifact& artifact : snapshot)
    {
        if (artifact.targetName == QStringLiteral("app"))
        {
            sawApp = !artifact.isTest;
        }
        if (artifact.targetName == QStringLiteral("tool"))
        {
            sawTool = !artifact.isTest;
        }
        if (artifact.targetName == QStringLiteral("app_test"))
        {
            sawTest = artifact.isTest && artifact.testNames.contains(QStringLiteral("app_test")) &&
                      artifact.testNames.contains(QStringLiteral("app_test_repeat"));
        }
    }
    check(sawApp, QStringLiteral("application is not marked as a test"));
    check(sawTool, QStringLiteral("tool is not marked as a test"));
    check(sawTest, QStringLiteral("CTest metadata marks the test executable"));
    check(service.artifactsForProject(QStringLiteral("project")).size() == 3,
          QStringLiteral("the snapshot is cached"));

    SuProjectManager::instance()->remove(QStringLiteral("project"), false);
    QcwPluginManager::instance()->removePlugin(QStringLiteral("gusu.ArtifactBuildSystem"));
    QcwPluginManager::instance()->removePlugin(QStringLiteral("gusu.TestProject"));
    QDir { temporary.path() }.removeRecursively();
    QDir { SuWorkspacePaths::pathFor(workspaceName) }.removeRecursively();

    if (failures == 0)
    {
        QTextStream { stdout } << "passed\n";
    }
    return failures == 0 ? 0 : 1;
}

#include "gusu_build_artifact_test.moc"
