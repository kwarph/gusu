// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// Regression: a Rust project must load while SuProjectManager::initialize() is still running,
// before the manager marks itself initialized. The Rust creator used to call
// validateAddition() from validateExisting(), which rejected every restored project with
// "No workspace is open.".

#include "SuProject.h"
#include "SuProjectManager.h"
#include "SuWorkspace.h"
#include "SuWorkspacePaths.h"

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QTextStream>

#include <QcwPluginLoader.h>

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
    QCoreApplication::setApplicationName(QStringLiteral("gusu-rust-project-restore-test"));
    QCoreApplication::setOrganizationName(QStringLiteral("gusu"));
    check(QcwPluginLoader::loadPlugin(QString { QStringLiteral(GUSU_PLUGIN_DIR) } +
                                      QStringLiteral("/libgsrustproject.so")),
          QStringLiteral("the Rust project plugin loads"));

    const QString workspaceName = QStringLiteral("rust-restore-%1").arg(QCoreApplication::applicationPid());
    QString error;
    check(SuWorkspacePaths::ensure(workspaceName, &error), QStringLiteral("workspace exists"));
    QTemporaryDir temporary;
    const QString location = temporary.path() + QStringLiteral("/rustapp");
    check(QDir {}.mkpath(location + QStringLiteral("/src")), QStringLiteral("project directory exists"));
    QFile manifest { location + QStringLiteral("/Cargo.toml") };
    check(manifest.open(QIODevice::WriteOnly), QStringLiteral("Cargo.toml is writable"));
    manifest.write("[package]\nname = \"rustapp\"\nversion = \"0.1.0\"\n");
    manifest.close();
    QFile source { location + QStringLiteral("/src/main.rs") };
    check(source.open(QIODevice::WriteOnly), QStringLiteral("main.rs is writable"));
    source.write("fn main() {}\n");
    source.close();

    SuWorkspace workspace { workspaceName };
    check(workspace.writeProject(QStringLiteral("rustapp"), QStringLiteral("gusu.SuRustProject"), location, true,
                                 &error),
          QStringLiteral("the project record is written: %1").arg(error));
    check(SuProjectManager::instance()->initialize(workspaceName, &error),
          QStringLiteral("the manager initializes: %1").arg(error));
    SuProject* project = SuProjectManager::instance()->getByName(QStringLiteral("rustapp"));
    check(project != nullptr, QStringLiteral("the Rust project is restored at startup"));
    check(project && project->isOpened(), QStringLiteral("the restored Rust project stays opened"));
    return failures == 0 ? 0 : 1;
}
