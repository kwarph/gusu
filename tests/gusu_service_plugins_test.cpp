// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// The service provider plugins: loading them registers Build, Editor, Language, Run and VCS
// in SuServices, and the host starts the eager ones without knowing which types they are.

#include "SuLanguageIds.h"
#include "SuBuildService.h"
#include "SuEditorService.h"
#include "SuLanguageService.h"
#include "SuRunService.h"
#include "SuToolchainProvider.h"
#include "SuVcsService.h"
#include "SuServices.h"
#include "TestPluginPaths.h"

#include <QApplication>
#include <QcwPluginLoader.h>
#include <QcwPluginManager.h>
#include <QcwPreferencesManager.h>
#include <QDir>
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
    QApplication app { argc, argv };
    QCoreApplication::setApplicationName(QStringLiteral("gusu-service-plugins-test"));

    SuServices::resetForTesting();

    check(loadGusuTestPlugin(QStringLiteral("libgsbuildservice.so")),
          QStringLiteral("the build service plugin loads"));
    check(preferencesManager->getPage(QStringLiteral("build")) == nullptr,
          QStringLiteral("the build service no longer registers a generic Build & Run page"));

    check(loadGusuTestPlugin(QStringLiteral("libgscppcmakebuild.so")),
          QStringLiteral("the CMake build-system plugin loads"));
    check(loadGusuTestPlugin(QStringLiteral("libgscpptoolchain.so")),
          QStringLiteral("the C/C++ toolchain plugin loads"));
    check(preferencesManager->getPage(QStringLiteral("cpp/build/systems/cmake")) != nullptr,
          QStringLiteral("the CMake plugin registers its own preferences page"));
    check(preferencesManager->getPage(QStringLiteral("cpp/build/toolchains")) != nullptr,
          QStringLiteral("the C/C++ toolchain plugin registers its own preferences page"));
    bool foundCppProvider = false;
    for (QcwPlugin* plugin : QcwPluginManager::instance()->getPluginsByCategory(QString(SuToolchainProvider::Category)))
    {
        auto* provider = qobject_cast<SuToolchainProvider*>(plugin);
        foundCppProvider = foundCppProvider || (provider && provider->descriptor().id == QStringLiteral("cpp"));
    }
    check(foundCppProvider, QStringLiteral("the C/C++ toolchain provider is registered"));

    check(loadGusuTestPlugin(QStringLiteral("libgseditorservice.so")),
          QStringLiteral("the editor service plugin loads"));
    check(loadGusuTestPlugin(QStringLiteral("libgscppclangd.so")),
          QStringLiteral("the language service plugin loads"));
    check(loadGusuTestPlugin(QStringLiteral("libgsrunservice.so")), QStringLiteral("the run service plugin loads"));
    check(loadGusuTestPlugin(QStringLiteral("libgsvcsservice.so")), QStringLiteral("the VCS service plugin loads"));
    check(preferencesManager->getPage(QStringLiteral("appearance/version-control")) != nullptr,
          QStringLiteral("the VCS plugin registers the Colors page"));

    check(SuServices::state<SuBuildService>() == SuServiceState::Constructed,
          QStringLiteral("loading registers the build service without starting it"));
    check(SuServices::state<SuEditorService>() == SuServiceState::Constructed,
          QStringLiteral("loading registers the editor service without starting it"));
    check(SuServices::state<SuLanguageService>(QString { SuLanguageIds::Cpp }) == SuServiceState::Constructed,
          QStringLiteral("loading registers the language service without starting it"));
    check(SuServices::state<SuRunService>() == SuServiceState::Constructed,
          QStringLiteral("loading registers the run service without starting it"));
    check(SuServices::state<SuVcsService>() == SuServiceState::Constructed,
          QStringLiteral("loading registers the VCS service without starting it"));

    QString error;
    check(SuServices::startEager(&error), QStringLiteral("the host starts the eager services: %1").arg(error));
    check(SuServices::state<SuBuildService>() == SuServiceState::Ready, QStringLiteral("the build service is ready"));
    check(SuServices::state<SuEditorService>() == SuServiceState::Ready, QStringLiteral("the editor service is ready"));
    check(SuServices::state<SuRunService>() == SuServiceState::Ready, QStringLiteral("the run service is ready"));
    check(SuServices::get<SuBuildService>() != nullptr, QStringLiteral("the build service is reachable"));
    check(SuServices::get<SuEditorService>() != nullptr, QStringLiteral("the editor service is reachable"));
    check(SuServices::get<SuLanguageService>(QString { SuLanguageIds::Cpp }) != nullptr,
          QStringLiteral("the language service is reachable"));
    check(SuServices::get<SuRunService>() != nullptr, QStringLiteral("the run service is reachable"));
    check(SuServices::state<SuVcsService>() == SuServiceState::Ready, QStringLiteral("the VCS service is ready"));
    check(SuServices::get<SuVcsService>() != nullptr, QStringLiteral("the VCS service is reachable"));

    SuServices::shutdown();
    return failures == 0 ? 0 : 1;
}
