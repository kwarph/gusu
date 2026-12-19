// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// The real C/C++ project plugins: load the built plugins, create one project per build system
// and inspect the generated skeleton and the CMake build adapter commands.

#include "SuBuildSystem.h"
#include "SuProject.h"
#include "SuProjectCreator.h"
#include "SuProjectManager.h"
#include "SuProjectPreferences.h"
#include "SuWorkspacePaths.h"

#include <QApplication>
#include <QcwPluginLoader.h>
#include <QcwPreferencesPage.h>
#include <QcwPluginManager.h>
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

SuProjectCreator* creatorFor(QStringView buildSystemId)
{
    for (QcwPlugin* plugin : QcwPluginManager::instance()->getPluginsByCategory(QStringLiteral("Project")))
    {
        auto* creator = qobject_cast<SuProjectCreator*>(plugin);
        if (creator && creator->buildSystemId() == buildSystemId)
        {
            return creator;
        }
    }
    return nullptr;
}

QString readFile(const QString& path)
{
    QFile file { path };
    if (!file.open(QIODevice::ReadOnly))
    {
        return {};
    }
    return QString::fromUtf8(file.readAll());
}

bool loadPlugin(const QString& directory, const QString& fileName)
{
    return QcwPluginLoader::loadPlugin(QDir { directory }.filePath(fileName));
}

} // namespace

int main(int argc, char** argv)
{
    QApplication app { argc, argv };
    QCoreApplication::setApplicationName(QStringLiteral("gusu-cpp-project-plugins-test"));
    QCoreApplication::setOrganizationName(QStringLiteral("gusu"));
    QCoreApplication::setOrganizationDomain(QStringLiteral("gusu.dev"));

    const QString pluginDirectory = QStringLiteral(GUSU_PLUGIN_DIR);
    check(loadPlugin(pluginDirectory, QStringLiteral("libgscppcmakeproject.so")),
          QStringLiteral("CMake project plugin loads"));
    check(loadPlugin(pluginDirectory, QStringLiteral("libgscppmakeproject.so")),
          QStringLiteral("Make project plugin loads"));
    check(loadPlugin(pluginDirectory, QStringLiteral("libgscppmesonproject.so")),
          QStringLiteral("Meson project plugin loads"));
    check(loadPlugin(pluginDirectory, QStringLiteral("libgscppcmakebuild.so")),
          QStringLiteral("CMake build-system plugin loads"));
    check(loadPlugin(pluginDirectory, QStringLiteral("libgscppmesonbuild.so")),
          QStringLiteral("Meson build-system plugin loads"));
    check(loadPlugin(pluginDirectory, QStringLiteral("libgscppmakebuild.so")),
          QStringLiteral("Make build-system plugin loads"));
    check(loadPlugin(pluginDirectory, QStringLiteral("libgscpptoolchain.so")),
          QStringLiteral("C/C++ toolchain plugin loads"));
    check(loadPlugin(pluginDirectory, QStringLiteral("libgscppsupport.so")),
          QStringLiteral("C/C++ support plugin loads"));

    const QString workspaceName = QStringLiteral("cpp-plugins-test-%1").arg(QCoreApplication::applicationPid());
    QString error;
    check(SuWorkspacePaths::ensure(workspaceName, &error), QStringLiteral("workspace is created: %1").arg(error));
    check(SuProjectManager::instance()->initialize(workspaceName, &error),
          QStringLiteral("project manager initializes: %1").arg(error));

    QTemporaryDir temporary;
    check(temporary.isValid(), QStringLiteral("temporary directory is available"));

    struct Case
    {
        QString buildSystemId;
        QString projectName;
        QString buildFile;
    };
    const QList<Case> cases = {
        { QStringLiteral("cmake"), QStringLiteral("cmakeapp"), QStringLiteral("CMakeLists.txt") },
        { QStringLiteral("make"), QStringLiteral("makeapp"), QStringLiteral("Makefile") },
        { QStringLiteral("meson"), QStringLiteral("mesonapp"), QStringLiteral("meson.build") },
    };

    for (const Case& testCase : cases)
    {
        SuProjectCreator* creator = creatorFor(testCase.buildSystemId);
        check(creator != nullptr, QStringLiteral("creator for '%1' is registered").arg(testCase.buildSystemId));
        if (!creator)
        {
            continue;
        }

        const QString location = QDir { temporary.path() }.filePath(testCase.projectName);
        SuProject* project = creator->create(testCase.projectName, location, &error);
        check(project != nullptr, QStringLiteral("%1 project is created: %2").arg(testCase.buildSystemId, error));
        if (!project)
        {
            continue;
        }

        // Project pages are plugin-contributed: exactly one build-system page and its Steps
        // page are project-scoped; the compiler list is machine-wide.
        QMap<QString, QcwPreferencesPage*> pages = SuProjectPreferences::createPages(project);
        for (const QString& system : { QStringLiteral("cmake"), QStringLiteral("meson"), QStringLiteral("make") })
        {
            check(pages.contains(QStringLiteral("cpp/build/systems/%1").arg(system)) ==
                      (testCase.buildSystemId == system),
                  QStringLiteral("%1 project %2 page filtering").arg(testCase.buildSystemId, system));
            check(pages.contains(QStringLiteral("cpp/build/systems/%1/steps").arg(system)) ==
                      (testCase.buildSystemId == system),
                  QStringLiteral("%1 project %2 Build Steps page filtering").arg(testCase.buildSystemId, system));
        }
        check(!pages.contains(QStringLiteral("cpp/build/toolchains")),
              QStringLiteral("%1 project has no machine-wide toolchain page").arg(testCase.buildSystemId));
        check(pages.contains(QStringLiteral("cpp/build/debugger")),
              QStringLiteral("%1 project gets the project Debugger page").arg(testCase.buildSystemId));
        qDeleteAll(pages);

        const QString buildFile = QDir { location }.filePath(testCase.buildFile);
        check(QFileInfo { buildFile }.isFile(), QStringLiteral("%1 is generated").arg(testCase.buildFile));
        check(QFileInfo { QDir { location }.filePath(QStringLiteral("main.cpp")) }.isFile(),
              QStringLiteral("main.cpp is generated for %1").arg(testCase.buildSystemId));
        check(readFile(buildFile).contains(testCase.projectName),
              QStringLiteral("%1 mentions the project name").arg(testCase.buildFile));
        if (testCase.buildSystemId == QStringLiteral("make"))
        {
            for (const QString& configuration : { QStringLiteral("debug"), QStringLiteral("release") })
            {
                const QString configDirectory = QDir { location }.filePath(QStringLiteral("build/%1").arg(configuration));
                check(QFileInfo { QDir { configDirectory }.filePath(QStringLiteral("Makefile")) }.isFile() &&
                          QFileInfo { QDir { configDirectory }.filePath(QStringLiteral("sources.mk")) }.isFile(),
                      QStringLiteral("Make generates build/%1/Makefile and sources.mk").arg(configuration));
            }
        }
        delete project;
    }

    // Every C/C++ project type has a matching build adapter, and each adapter's commands use
    // the tool its project declares.
    for (const Case& testCase : cases)
    {
        SuBuildSystem* buildSystem = nullptr;
        for (QcwPlugin* plugin : QcwPluginManager::instance()->getPluginsByCategory(QStringLiteral("BuildSystem")))
        {
            auto* candidate = qobject_cast<SuBuildSystem*>(plugin);
            if (candidate && candidate->buildSystemId() == testCase.buildSystemId)
            {
                buildSystem = candidate;
                break;
            }
        }
        check(buildSystem != nullptr,
              QStringLiteral("%1 build adapter is discoverable").arg(testCase.buildSystemId));
        if (!buildSystem)
        {
            continue;
        }

        SuBuildRequest request;
        request.projectName = testCase.projectName;
        request.projectDirectory = QDir { temporary.path() }.filePath(testCase.projectName);
        request.configuration.buildDirectory =
            QDir { request.projectDirectory }.filePath(QStringLiteral("build/debug"));
        request.configuration.buildType = QStringLiteral("Debug");

        const QList<SuBuildCommand> configure = buildSystem->configureCommands(request);
        const QList<SuBuildCommand> build = buildSystem->buildCommands(request);
        if (buildSystem->descriptor().hasConfigureStep)
        {
            check(!configure.isEmpty() && configure.first().program == testCase.buildSystemId,
                  QStringLiteral("%1 configure command uses the declared tool").arg(testCase.buildSystemId));
        }
        else
        {
            check(configure.isEmpty(),
                  QStringLiteral("%1 declares no configure step and returns no command").arg(testCase.buildSystemId));
        }
        check(!build.isEmpty() && build.first().program == testCase.buildSystemId,
              QStringLiteral("%1 build command uses the declared tool").arg(testCase.buildSystemId));
        if (testCase.buildSystemId == QStringLiteral("make"))
        {
            check(buildSystem->isConfigured(request),
                  QStringLiteral("a project-root Makefile counts as configured"));
        }
        else
        {
            check(!buildSystem->isConfigured(request),
                  QStringLiteral("an unconfigured %1 build directory is detected").arg(testCase.buildSystemId));
        }
    }

    QDir { temporary.path() }.removeRecursively();
    QDir { SuWorkspacePaths::pathFor(workspaceName) }.removeRecursively();

    if (failures == 0)
    {
        QTextStream { stdout } << "passed\n";
    }
    return failures == 0 ? 0 : 1;
}
