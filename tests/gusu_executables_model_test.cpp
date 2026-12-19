// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// Executables model and proxy: project/config/tests grouping and the Show Tests gate.

#include "SuExecutablesModel.h"
#include "SuExecutablesProxyModel.h"

#include <QApplication>
#include <QTextStream>
#include <QcwTreeProxyModel.h>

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

SuBuildArtifact artifact(const QString& target, const QString& configurationId,
                         const QString& configurationLabel, bool isTest)
{
    SuBuildArtifact value;
    value.projectName = QStringLiteral("project");
    value.targetName = target;
    value.path = QStringLiteral("/tmp/build/%1/bin/%2").arg(configurationId, target);
    value.configurationId = configurationId;
    value.configurationLabel = configurationLabel;
    value.buildDirectory = QStringLiteral("/tmp/build/%1").arg(configurationId);
    value.kind = SuBuildArtifactKind::Executable;
    value.isTest = isTest;
    if (isTest)
    {
        value.testNames = { target + QStringLiteral("_test") };
    }
    value.discovery = QStringLiteral("test");
    return value;
}

} // namespace

int main(int argc, char** argv)
{
    QApplication app { argc, argv };

    SuExecutablesModel model;
    model.setProjects({ QStringLiteral("project") });
    model.setArtifacts(QStringLiteral("project"),
                       { artifact(QStringLiteral("app"), QStringLiteral("debug"), QStringLiteral("Debug"), false),
                         artifact(QStringLiteral("app_test"), QStringLiteral("debug"), QStringLiteral("Debug"), true),
                         artifact(QStringLiteral("app"), QStringLiteral("release"), QStringLiteral("Release"), false) });

    const QModelIndex project = model.index(0, 0);
    check(project.isValid() && project.data().toString() == QStringLiteral("project"),
          QStringLiteral("project row is present"));
    check(model.rowCount(project) == 2, QStringLiteral("project has two configuration groups"));
    const QModelIndex debug = model.index(0, 0, project);
    const QModelIndex release = model.index(1, 0, project);
    check(debug.data().toString() == QStringLiteral("Debug"), QStringLiteral("Debug group is first"));
    check(release.data().toString() == QStringLiteral("Release"), QStringLiteral("Release group follows"));
    check(debug.data(SuExecutablesModel::ConfigurationIdRole).toString() == QStringLiteral("debug"),
          QStringLiteral("configuration id role is exposed"));
    check(model.rowCount(debug) == 2, QStringLiteral("Debug contains an app and the Tests group"));
    check(model.index(0, 0, debug).data().toString() == QStringLiteral("app"),
          QStringLiteral("application row is present"));
    const QModelIndex tests = model.index(1, 0, debug);
    check(tests.data().toString() == QStringLiteral("Tests (1)"), QStringLiteral("Tests group count is shown"));
    check(tests.data(SuExecutablesModel::IsTestsGroupRole).toBool(),
          QStringLiteral("Tests group role is exposed"));
    check(model.rowCount(tests) == 1, QStringLiteral("Tests group contains the test"));
    const QModelIndex test = model.index(0, 0, tests);
    check(test.data().toString() == QStringLiteral("app_test"), QStringLiteral("test row is present"));
    check(test.data(SuExecutablesModel::IsTestRole).toBool(), QStringLiteral("test row is marked"));
    check(test.data(SuExecutablesModel::ArtifactRole).value<SuBuildArtifact>().isTest,
          QStringLiteral("artifact role carries test metadata"));

    SuExecutablesProxyModel proxy;
    proxy.setSourceModel(&model);
    check(proxy.rowCount() == 1, QStringLiteral("proxy keeps the project row"));
    const QModelIndex proxyProject = proxy.index(0, 0);
    const QModelIndex proxyDebug = proxy.index(0, 0, proxyProject);
    check(proxy.rowCount(proxyDebug) == 1, QStringLiteral("tests are hidden by default"));
    check(proxyDebug.data().toString() == QStringLiteral("Debug"), QStringLiteral("proxy keeps the configuration"));

    proxy.setShowTests(true);
    check(proxy.rowCount(proxyDebug) == 2, QStringLiteral("Show Tests reveals the Tests group"));
    const QModelIndex proxyTests = proxy.index(1, 0, proxyDebug);
    check(proxyTests.data().toString() == QStringLiteral("Tests (1)"), QStringLiteral("proxy shows the Tests group"));
    check(proxy.rowCount(proxyTests) == 1, QStringLiteral("proxy shows the test row"));

    proxy.setShowTests(false);
    check(proxy.rowCount(proxyDebug) == 1, QStringLiteral("hiding tests removes the group again"));

    // A configuration with only tests must disappear rather than leave an empty group.
    model.setArtifacts(QStringLiteral("project"),
                       { artifact(QStringLiteral("app"), QStringLiteral("debug"), QStringLiteral("Debug"), false),
                         artifact(QStringLiteral("only_test"), QStringLiteral("release"), QStringLiteral("Release"), true) });
    check(proxy.rowCount() == 1, QStringLiteral("project remains because Debug has an application"));
    const QModelIndex updatedProject = proxy.index(0, 0);
    check(proxy.rowCount(updatedProject) == 1, QStringLiteral("a tests-only configuration is hidden"));
    check(proxy.index(0, 0, updatedProject).data().toString() == QStringLiteral("Debug"),
          QStringLiteral("the remaining configuration is Debug"));

    proxy.setShowTests(true);
    check(proxy.rowCount(updatedProject) == 2, QStringLiteral("Show Tests reveals the tests-only configuration"));

    model.setProjects({});
    check(model.rowCount() == 0, QStringLiteral("clearing projects empties the model"));

    if (failures == 0)
    {
        QTextStream { stdout } << "passed\n";
    }
    return failures == 0 ? 0 : 1;
}
