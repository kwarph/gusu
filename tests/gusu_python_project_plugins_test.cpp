// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// Python project/profile plugins: creator skeleton, page filtering, interpreter toolchain,
// internal script artifacts and the removal of the build-configuration pages.

#include "SuBuildSystem.h"
#include "SuProject.h"
#include "SuProjectCreator.h"
#include "SuProjectManager.h"
#include "SuProjectPreferences.h"
#include "SuToolchainProvider.h"
#include "SuWorkspacePaths.h"
#include "TestPluginPaths.h"
#include "TestTools.h"

#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QEvent>
#include <QFile>
#include <QLabel>
#include <QLineEdit>
#include <QTemporaryDir>
#include <QTextStream>
#include <QTreeWidget>

#include <QcwPluginLoader.h>
#include <QcwPluginManager.h>
#include <QcwPreferencesManager.h>
#include <QcwPreferencesPage.h>
#include <QcwTranslations.h>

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

QString readFile(const QString& path)
{
    QFile file { path };
    if (!file.open(QIODevice::ReadOnly))
    {
        return {};
    }
    return QString::fromUtf8(file.readAll());
}

bool writeFile(const QString& path, const QByteArray& content)
{
    QDir {}.mkpath(QFileInfo { path }.absolutePath());
    QFile file { path };
    return file.open(QIODevice::WriteOnly | QIODevice::Truncate) && file.write(content) == content.size();
}
} // namespace

int main(int argc, char** argv)
{
    QApplication app { argc, argv };
    QCoreApplication::setApplicationName(QStringLiteral("gusu-python-project-plugins-test"));
    QCoreApplication::setOrganizationName(QStringLiteral("gusu"));
    QcwTranslations::setCatalogDirectories({ QStringLiteral(GUSU_TRANSLATIONS_DIR) });
    QcwTranslations::registerCatalogBase(QStringLiteral("gusu"));
    QcwTranslations::setLanguage(QStringLiteral("zh_CN"));

    check(loadGusuTestPlugin(QStringLiteral("gspythonproject")), QStringLiteral("Python project plugin loads"));
    check(loadGusuTestPlugin(QStringLiteral("gspythonbuild")), QStringLiteral("Python build-system plugin loads"));
    check(loadGusuTestPlugin(QStringLiteral("gspythontoolchain")), QStringLiteral("Python toolchain plugin loads"));
    check(loadGusuTestPlugin(QStringLiteral("gspythonanalyzer")),
          QStringLiteral("Python language service plugin loads"));
    check(loadGusuTestPlugin(QStringLiteral("gscppcmakebuild")), QStringLiteral("CMake build-system plugin loads"));
    check(preferencesManager->getPage(QStringLiteral("python/toolchains")) != nullptr,
          QStringLiteral("the Python plugins register the Interpreter page"));
    check(preferencesManager->getPage(QStringLiteral("python/build/systems/python")) == nullptr,
          QStringLiteral("Python contributes no build-configuration preference page"));
    if (auto* page = preferencesManager->getPage(QStringLiteral("python/toolchains")))
    {
        check(page->findChild<QTreeWidget*>(QStringLiteral("pythonInterpreterTree")) != nullptr,
              QStringLiteral("the Python Interpreter page renders the interpreter list"));
    }
    if (auto* page = preferencesManager->getPage(QStringLiteral("lsp/python/tools")))
    {
        check(page->findChild<QComboBox*>(QStringLiteral("pythonTypeChecker")) != nullptr,
              QStringLiteral("the Python Tools page selects the type checker"));
        auto* formatter = page->findChild<QComboBox*>(QStringLiteral("pythonFormatter"));
        check(formatter != nullptr && formatter->findData(QStringLiteral("ruff")) >= 0 &&
                  formatter->findData(QStringLiteral("black")) >= 0,
              QStringLiteral("the Python Tools page selects Ruff or Black as the formatter"));
        check(page->findChild<QLineEdit*>(QStringLiteral("pythonFormatterExecutable")) != nullptr,
              QStringLiteral("the Python Tools page offers a formatter executable override"));

        auto* typeCheckerLabel = page->findChild<QLabel*>(QStringLiteral("pythonTypeCheckerLabel"));
        auto* formatterLabel = page->findChild<QLabel*>(QStringLiteral("pythonFormatterLabel"));
        auto* note = page->findChild<QLabel*>(QStringLiteral("pythonToolsNote"));
        const QString typeCheckerText = QCoreApplication::translate("SuPythonAnalyzerPreferencesPage", "Type checker:");
        const QString formatterText = QCoreApplication::translate("SuPythonAnalyzerPreferencesPage", "Formatter:");
        check(typeCheckerLabel && typeCheckerLabel->text() == typeCheckerText && !typeCheckerText.isEmpty() &&
                  formatterLabel && formatterLabel->text() == formatterText && note &&
                  note->text() == QCoreApplication::translate("SuPythonAnalyzerPreferencesPage",
                                                              "The tools are looked up in the selected "
                                                              "interpreter's environment first, then PATH, "
                                                              "then uvx — the same order PyCharm uses. The "
                                                              "project's selected Python interpreter is "
                                                              "passed to the type checker as pythonPath."),
              QStringLiteral("the Python Tools page starts in the current language"));
        QcwTranslations::setLanguage(QStringLiteral("en"));
        QEvent languageChange { QEvent::LanguageChange };
        QCoreApplication::sendEvent(page, &languageChange);
        check(typeCheckerLabel && typeCheckerLabel->text() == QStringLiteral("Type checker:") && formatterLabel &&
                  formatterLabel->text() == QStringLiteral("Formatter:") && note &&
                  note->text().startsWith(QStringLiteral("The tools are looked up")),
              QStringLiteral("the Python Tools form labels follow a live language switch"));
    }
    bool foundPythonProvider = false;
    for (QcwPlugin* plugin : QcwPluginManager::instance()->getPluginsByCategory(QString(SuToolchainProvider::Category)))
    {
        auto* provider = qobject_cast<SuToolchainProvider*>(plugin);
        foundPythonProvider =
            foundPythonProvider || (provider && provider->descriptor().id == QStringLiteral("python") &&
                                    provider->descriptor().entriesAreInterpreters);
    }
    check(foundPythonProvider, QStringLiteral("the Python interpreter toolchain provider is registered"));

    SuProjectCreator* creator = nullptr;
    for (QcwPlugin* plugin : QcwPluginManager::instance()->getPluginsByCategory(QStringLiteral("Project")))
    {
        auto* candidate = qobject_cast<SuProjectCreator*>(plugin);
        if (candidate && candidate->buildSystemId() == QStringLiteral("python"))
        {
            creator = candidate;
            break;
        }
    }
    check(creator != nullptr, QStringLiteral("the Python project creator is registered"));
    if (!creator)
    {
        return 1;
    }
    check(creator->toolchainProviderId() == QStringLiteral("python"),
          QStringLiteral("the Python project uses the Python toolchain provider"));

    const QString workspaceName = QStringLiteral("python-plugins-test-%1").arg(QCoreApplication::applicationPid());
    QString error;
    check(SuWorkspacePaths::ensure(workspaceName, &error), QStringLiteral("workspace is created: %1").arg(error));
    check(SuProjectManager::instance()->initialize(workspaceName, &error),
          QStringLiteral("project manager initializes: %1").arg(error));

    QTemporaryDir temporary;
    const QString location = temporary.path() + QStringLiteral("/pyapp");
    SuProject* project = creator->create(QStringLiteral("pyapp"), location, &error);
    check(project != nullptr, QStringLiteral("the Python project is created: %1").arg(error));
    if (project)
    {
        check(readFile(location + QStringLiteral("/pyproject.toml")).contains(QStringLiteral("name = \"pyapp\"")),
              QStringLiteral("pyproject.toml is generated"));
        check(readFile(location + QStringLiteral("/main.py")).contains(QStringLiteral("def main()")),
              QStringLiteral("main.py is generated"));

        QMap<QString, QcwPreferencesPage*> pages = SuProjectPreferences::createPages(project);
        check(!pages.contains(QStringLiteral("python/build/systems/python")) &&
                  !pages.contains(QStringLiteral("python/build/systems/python/steps")),
              QStringLiteral("the Python project exposes no Build/Debug/Release pages"));
        check(!pages.contains(QStringLiteral("cpp/build/systems/cmake")) &&
                  !pages.contains(QStringLiteral("rust/build/systems/cargo")),
              QStringLiteral("the Python project does not get C++/Rust pages"));
        qDeleteAll(pages);
    }

    // The adapter turns project scripts into Script artifacts with the interpreter runner.
    SuBuildSystem* pythonBuild = nullptr;
    for (QcwPlugin* plugin : QcwPluginManager::instance()->getPluginsByCategory(QString(SuBuildSystem::Category)))
    {
        auto* system = qobject_cast<SuBuildSystem*>(plugin);
        if (system && system->buildSystemId() == QStringLiteral("python"))
        {
            pythonBuild = system;
            break;
        }
    }
    check(pythonBuild != nullptr, QStringLiteral("the Python build system is registered"));
    if (pythonBuild)
    {
        check(pythonBuild->descriptor().hasBuildStep == false && pythonBuild->descriptor().hasConfigureStep == false,
              QStringLiteral("Python declares no configure or build step"));
        QTemporaryDir artifactDirectory;
        const QString projectRoot = artifactDirectory.path() + QStringLiteral("/scripts");
        check(writeFile(projectRoot + QStringLiteral("/app.py"), QByteArrayLiteral("print('app')\n")),
              QStringLiteral("the script fixture is written"));
        check(writeFile(projectRoot + QStringLiteral("/pkg/util.py"), QByteArrayLiteral("VALUE = 1\n")),
              QStringLiteral("the module fixture is written"));
        check(writeFile(projectRoot + QStringLiteral("/.venv/ignored.py"), QByteArrayLiteral("x = 1\n")),
              QStringLiteral("the virtualenv fixture is written"));

        SuBuildRequest request;
        request.projectName = QStringLiteral("pyapp");
        request.projectDirectory = projectRoot;
        request.configuration.id = QStringLiteral("debug");
        request.configuration.buildDirectory = projectRoot;
        const QString interpreter = gusuTestToolPath();
        request.tools.insert(QStringLiteral("python"), interpreter);
        const QList<SuBuildArtifact> artifacts = pythonBuild->artifacts(request);
        bool sawApp = false;
        bool sawModule = false;
        bool sawVenv = false;
        for (const SuBuildArtifact& artifact : artifacts)
        {
            sawApp = sawApp || artifact.targetName == QStringLiteral("app.py");
            sawModule = sawModule || artifact.targetName == QStringLiteral("pkg/util.py");
            sawVenv = sawVenv || artifact.targetName.contains(QStringLiteral(".venv"));
            if (artifact.targetName == QStringLiteral("app.py"))
            {
                check(artifact.kind == SuBuildArtifactKind::Script && artifact.runnerProgram == interpreter &&
                          artifact.debugAdapterProgram == interpreter &&
                          artifact.debugAdapterArguments.contains(QStringLiteral("debugpy.adapter")),
                      QStringLiteral("scripts carry the interpreter runner and debugpy adapter"));
            }
        }
        check(sawApp && sawModule && !sawVenv, QStringLiteral("the adapter lists project scripts and skips .venv"));
    }

    return failures == 0 ? 0 : 1;
}
