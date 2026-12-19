// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// Rust project plugin: Cargo project skeleton and plugin-contributed page filtering.

#include "SuProject.h"
#include "SuProjectCreator.h"
#include "SuProjectManager.h"
#include "SuProjectPreferences.h"
#include "SuToolchainProvider.h"
#include "SuWorkspacePaths.h"

#include <QApplication>
#include <QComboBox>
#include <QcwPluginLoader.h>
#include <QcwPluginManager.h>
#include <QcwPreferencesManager.h>
#include <QcwPreferencesPage.h>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QTreeWidget>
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

bool loadPlugin(const QString& directory, const QString& fileName)
{
    return QcwPluginLoader::loadPlugin(QDir { directory }.filePath(fileName));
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
} // namespace

int main(int argc, char** argv)
{
    QApplication app { argc, argv };
    QCoreApplication::setApplicationName(QStringLiteral("gusu-rust-project-plugins-test"));
    QCoreApplication::setOrganizationName(QStringLiteral("gusu"));

    const QString pluginDirectory = QStringLiteral(GUSU_PLUGIN_DIR);
    check(loadPlugin(pluginDirectory, QStringLiteral("libgsrustproject.so")),
          QStringLiteral("Rust project plugin loads"));
    check(loadPlugin(pluginDirectory, QStringLiteral("libgscargobuild.so")),
          QStringLiteral("Cargo build-system plugin loads"));
    check(loadPlugin(pluginDirectory, QStringLiteral("libgsrusttoolchain.so")),
          QStringLiteral("Rust toolchain plugin loads"));
    check(loadPlugin(pluginDirectory, QStringLiteral("libgscppcmakebuild.so")),
          QStringLiteral("CMake build-system plugin loads"));
    check(loadPlugin(pluginDirectory, QStringLiteral("libgscpptoolchain.so")),
          QStringLiteral("C/C++ toolchain plugin loads"));
    check(preferencesManager->getPage(QStringLiteral("rust/build/systems/cargo")) != nullptr &&
              preferencesManager->getPage(QStringLiteral("rust/build/toolchains")) != nullptr,
          QStringLiteral("the Cargo/Rust plugins register their pages"));
    if (auto* page = preferencesManager->getPage(QStringLiteral("rust/build/toolchains")))
    {
        check(page->findChild<QTreeWidget*>(QStringLiteral("rustToolchainTree")) != nullptr,
              QStringLiteral("the Rust Tool Chains page is the rustup list"));
    }
    if (auto* page = preferencesManager->getPage(QStringLiteral("rust/build/systems/cargo")))
    {
        check(page->findChild<QComboBox*>(QStringLiteral("buildOption_build_cargo_defaultToolchain")) != nullptr,
              QStringLiteral("the Cargo page selects a default Rust tool chain"));
    }
    bool foundRustProvider = false;
    for (QcwPlugin* plugin : QcwPluginManager::instance()->getPluginsByCategory(QString(SuToolchainProvider::Category)))
    {
        auto* provider = qobject_cast<SuToolchainProvider*>(plugin);
        foundRustProvider = foundRustProvider || (provider && provider->descriptor().id == QStringLiteral("rust"));
    }
    check(foundRustProvider, QStringLiteral("the Rust toolchain provider is registered"));

    SuProjectCreator* creator = nullptr;
    for (QcwPlugin* plugin : QcwPluginManager::instance()->getPluginsByCategory(QStringLiteral("Project")))
    {
        auto* candidate = qobject_cast<SuProjectCreator*>(plugin);
        if (candidate && candidate->buildSystemId() == QStringLiteral("cargo"))
        {
            creator = candidate;
            break;
        }
    }
    check(creator != nullptr, QStringLiteral("the Cargo project creator is registered"));
    if (!creator)
    {
        return 1;
    }
    check(creator->toolchainProviderId() == QStringLiteral("rust"),
          QStringLiteral("the Cargo project uses the Rust toolchain provider"));

    const QString workspaceName = QStringLiteral("rust-plugins-test-%1").arg(QCoreApplication::applicationPid());
    QString error;
    check(SuWorkspacePaths::ensure(workspaceName, &error), QStringLiteral("workspace is created: %1").arg(error));
    check(SuProjectManager::instance()->initialize(workspaceName, &error),
          QStringLiteral("project manager initializes: %1").arg(error));

    QTemporaryDir temporary;
    const QString location = temporary.path() + QStringLiteral("/rustapp");
    SuProject* project = creator->create(QStringLiteral("rustapp"), location, &error);
    check(project != nullptr, QStringLiteral("the Rust project is created: %1").arg(error));
    if (project)
    {
        const QString manifest = readFile(location + QStringLiteral("/Cargo.toml"));
        check(manifest.contains(QStringLiteral("name = \"rustapp\"")) &&
                  manifest.contains(QStringLiteral("edition = \"2024\"")),
              QStringLiteral("Cargo.toml is generated"));
        check(readFile(location + QStringLiteral("/src/main.rs")).contains(QStringLiteral("fn main()")),
              QStringLiteral("src/main.rs is generated"));

        QMap<QString, QcwPreferencesPage*> pages = SuProjectPreferences::createPages(project);
        check(pages.contains(QStringLiteral("rust/build/systems/cargo")),
              QStringLiteral("the Rust project gets the Cargo page"));
        check(pages.contains(QStringLiteral("rust/build/debugger")),
              QStringLiteral("the Rust project gets the project Debugger page"));
        check(pages.contains(QStringLiteral("rust/build/systems/cargo/steps")),
              QStringLiteral("the Rust project gets the Build Steps page"));
        check(!pages.contains(QStringLiteral("cpp/build/systems/cmake")) &&
                  !pages.contains(QStringLiteral("cpp/build/toolchains")),
              QStringLiteral("the Rust project does not get CMake/C++ pages"));
        qDeleteAll(pages);
    }

    return failures == 0 ? 0 : 1;
}
