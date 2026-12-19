// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// SuRustAnalyzerRootDiscovery: Cargo/rust-project.json discovery bounded by the gusu project.

#include "SuRustAnalyzerRootDiscovery.h"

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

bool writeFile(const QString& path, const QByteArray& contents = QByteArrayLiteral("x"))
{
    QDir {}.mkpath(QFileInfo { path }.absolutePath());
    QFile file { path };
    return file.open(QIODevice::WriteOnly | QIODevice::Truncate) && file.write(contents) == contents.size();
}

QString join(const QString& base, const QString& relative)
{
    return QDir { base }.filePath(relative);
}
} // namespace

int main(int argc, char** argv)
{
    QCoreApplication app { argc, argv };

    QTemporaryDir temporary;
    if (!temporary.isValid())
    {
        QTextStream { stderr } << "FAIL: cannot create a temporary directory\n";
        return 1;
    }

    const QString repo = join(temporary.path(), QStringLiteral("repo"));
    const QString project = join(repo, QStringLiteral("app"));
    const QString source = join(project, QStringLiteral("src/main.rs"));
    check(writeFile(source, QByteArrayLiteral("fn main() {}\n")), QStringLiteral("the source fixture is written"));

    const QList<SuLspProject> projects { { QStringLiteral("app"), project } };

    // A Cargo manifest in the project root wins over an ancestor marker.
    check(writeFile(join(project, QStringLiteral("Cargo.toml")), QByteArrayLiteral("[package]\nname = \"app\"\n")),
          QStringLiteral("the Cargo manifest is written"));
    check(writeFile(join(repo, QStringLiteral("Cargo.toml")), QByteArrayLiteral("[workspace]\n")),
          QStringLiteral("the ancestor Cargo manifest is written"));
    SuLspRoot root = SuRustAnalyzerRootDiscovery::discover(source, projects);
    check(root.root == project, QStringLiteral("the nearest Cargo manifest is the root"));
    check(root.projectName == QStringLiteral("app"), QStringLiteral("the containing project is attached"));

    // A nearer marker wins.
    const QString member = join(project, QStringLiteral("member"));
    const QString memberSource = join(member, QStringLiteral("src/lib.rs"));
    check(writeFile(memberSource, QByteArrayLiteral("pub fn f() {}\n")), QStringLiteral("the member fixture is written"));
    check(writeFile(join(member, QStringLiteral("Cargo.toml")), QByteArrayLiteral("[package]\nname = \"member\"\n")),
          QStringLiteral("the member manifest is written"));
    root = SuRustAnalyzerRootDiscovery::discover(memberSource, projects);
    check(root.root == member, QStringLiteral("a nearer member manifest wins"));

    // rust-project.json identifies a non-Cargo project.
    const QString nonCargo = join(project, QStringLiteral("noncargo"));
    const QString nonCargoSource = join(nonCargo, QStringLiteral("src/lib.rs"));
    check(writeFile(nonCargoSource, QByteArrayLiteral("pub fn g() {}\n")),
          QStringLiteral("the rust-project.json fixture is written"));
    check(writeFile(join(nonCargo, QStringLiteral("rust-project.json")), QByteArrayLiteral("{}\n")),
          QStringLiteral("rust-project.json is written"));
    root = SuRustAnalyzerRootDiscovery::discover(nonCargoSource, projects);
    check(root.root == nonCargo, QStringLiteral("rust-project.json is a root marker"));

    // Without a marker the project boundary is the fallback.
    const QString noMarker = join(project, QStringLiteral("plain/src/lib.rs"));
    check(writeFile(noMarker, QByteArrayLiteral("pub fn h() {}\n")), QStringLiteral("the marker-less fixture is written"));
    root = SuRustAnalyzerRootDiscovery::discover(noMarker, projects);
    check(root.root == project, QStringLiteral("the project root is the fallback"));

    // An ancestor Cargo.toml above the project boundary must not capture the file.
    const QString boundaryProject = join(repo, QStringLiteral("bounded"));
    const QString boundarySource = join(boundaryProject, QStringLiteral("src/lib.rs"));
    check(writeFile(boundarySource, QByteArrayLiteral("pub fn i() {}\n")),
          QStringLiteral("the boundary fixture is written"));
    root = SuRustAnalyzerRootDiscovery::discover(boundarySource, { { QStringLiteral("bounded"), boundaryProject } });
    check(root.root == boundaryProject, QStringLiteral("discovery does not cross above the project"));
    check(root.projectName == QStringLiteral("bounded"), QStringLiteral("the boundary project is attached"));

    // A file outside every project falls back to its own directory.
    const QString outside = join(temporary.path(), QStringLiteral("outside/lib.rs"));
    check(writeFile(outside, QByteArrayLiteral("pub fn j() {}\n")), QStringLiteral("the outside fixture is written"));
    root = SuRustAnalyzerRootDiscovery::discover(outside, {});
    check(root.root == join(temporary.path(), QStringLiteral("outside")),
          QStringLiteral("a project-less file uses its directory"));

    return failures == 0 ? 0 : 1;
}
