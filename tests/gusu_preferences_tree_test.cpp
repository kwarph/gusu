// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// The gusu preferences tree: category titles, sibling order, and the pages the plugins register.

#include "SuGlobalPreferencesPage.h"
#include "SuPreferenceCategories.h"
#include "SuPreferencesOverviewPage.h"

#include <QApplication>
#include <QLabel>
#include <QMetaObject>
#include <QStandardItemModel>
#include <QTreeView>
#include <QcwPluginLoader.h>
#include <QcwPreferencesManager.h>
#include <QcwPreferencesPage.h>
#include <QcwPreferencesWidget.h>

#include <cstdio>

namespace
{

int failures = 0;

const QString& pluginDirectory()
{
    static const QString directory = QStringLiteral(GUSU_PLUGIN_DIR);
    return directory;
}

void check(bool ok, const QString& message)
{
    std::fprintf(stderr, "%s %s\n", ok ? "ok  " : "FAIL", qUtf8Printable(message));
    if (!ok)
    {
        ++failures;
    }
}

void load(const QString& name, const QString& what)
{
    check(QcwPluginLoader::loadPlugin(pluginDirectory() + QLatin1Char('/') + name), what);
}

void settle()
{
    for (int i = 0; i < 5; ++i)
    {
        QCoreApplication::processEvents();
    }
}

QString entryText(const QAbstractItemModel* model, const QModelIndex& parent, int row)
{
    return model->index(row, 0, parent).data().toString();
}

int rowOf(const QAbstractItemModel* model, const QModelIndex& parent, const QString& text)
{
    for (int row = 0; row < model->rowCount(parent); ++row)
    {
        if (entryText(model, parent, row) == text)
        {
            return row;
        }
    }
    return -1;
}

void checkOrder(const QAbstractItemModel* model,
                const QModelIndex& parent,
                const QStringList& expected,
                const QString& what)
{
    QStringList actual;
    for (int row = 0; row < model->rowCount(parent); ++row)
    {
        actual.append(entryText(model, parent, row));
    }
    check(actual == expected, QStringLiteral("%1: %2").arg(what, actual.join(QLatin1String(", "))));
}

QModelIndex child(const QAbstractItemModel* model, const QModelIndex& parent, const QString& text)
{
    return model->index(rowOf(model, parent, text), 0, parent);
}

} // namespace

int main(int argc, char* argv[])
{
    QApplication application { argc, argv };
    QCoreApplication::setApplicationName(QStringLiteral("gusu-preferences-tree-test"));
    QCoreApplication::setOrganizationName(QStringLiteral("gusu"));

    load(QStringLiteral("libgseditorservice.so"), QStringLiteral("the editor service plugin loads"));
    load(QStringLiteral("libgscppclangd.so"), QStringLiteral("the clangd plugin loads"));
    load(QStringLiteral("libgscppsupport.so"), QStringLiteral("the C/C++ support plugin loads"));
    load(QStringLiteral("libgscppeditor.so"), QStringLiteral("the C/C++ editor plugin loads"));
    load(QStringLiteral("libgscpptoolchain.so"), QStringLiteral("the C/C++ toolchain plugin loads"));
    load(QStringLiteral("libgscppcmakebuild.so"), QStringLiteral("the CMake build-system plugin loads"));
    load(QStringLiteral("libgscppmesonbuild.so"), QStringLiteral("the Meson build-system plugin loads"));
    load(QStringLiteral("libgscppmakebuild.so"), QStringLiteral("the Make build-system plugin loads"));
    load(QStringLiteral("libgscargobuild.so"), QStringLiteral("the Cargo build-system plugin loads"));
    load(QStringLiteral("libgsrusttoolchain.so"), QStringLiteral("the Rust toolchain plugin loads"));
    load(QStringLiteral("libgsvcsservice.so"), QStringLiteral("the VCS service plugin loads"));

    // The workbench registers the Global page itself; a plugin-only test process must do it.
    if (!preferencesManager->getPage(QStringLiteral("global")))
    {
        auto* page = new SuGlobalPreferencesPage;
        if (!preferencesManager->registerPage(page))
        {
            delete page;
        }
    }
    registerGusuPreferenceCategories();
    registerGusuPreferenceOverviews();
    check(preferencesManager->categoryLabel(QStringLiteral("lsp/rust")) == QStringLiteral("Rust"),
          QStringLiteral("the Rust language-service category has its own label"));

    QcwPreferencesWidget widget { preferencesManager->allPages(), {} };
    widget.resize(900, 600);
    widget.show();
    settle();

    auto* tree = widget.findChild<QTreeView*>();
    check(tree != nullptr, QStringLiteral("the preferences widget has a tree"));
    if (!tree)
    {
        return 1;
    }

    const QAbstractItemModel* model = tree->model();
    const QModelIndex root;

    checkOrder(model, root,
               { QStringLiteral("Global"), QStringLiteral("Appearance"), QStringLiteral("C/C++"),
                 QStringLiteral("Rust"), QStringLiteral("Editor"), QStringLiteral("Language Service"),
                 QStringLiteral("Version Control") },
               QStringLiteral("top-level categories follow the product order"));

    const QModelIndex appearance = child(model, root, QStringLiteral("Appearance"));
    checkOrder(model, appearance, { QStringLiteral("Editor"), QStringLiteral("Version Control") },
               QStringLiteral("Appearance groups the editor and VCS colours"));

    const QModelIndex cpp = child(model, root, QStringLiteral("C/C++"));
    checkOrder(model, cpp,
               { QStringLiteral("Build & Run"), QStringLiteral("File Naming"), QStringLiteral("File Header"),
                 QStringLiteral("File Templates"), QStringLiteral("Outline") },
               QStringLiteral("the C/C++ tree is grouped by project concern"));

    const QModelIndex build = child(model, cpp, QStringLiteral("Build & Run"));
    checkOrder(model, build,
               { QStringLiteral("Tool Chains"), QStringLiteral("Build Systems"), QStringLiteral("Debugger") },
               QStringLiteral("Build & Run groups the toolchain, build-system and debugger pages"));

    const QModelIndex systems = child(model, build, QStringLiteral("Build Systems"));
    checkOrder(model, systems, { QStringLiteral("CMake"), QStringLiteral("Meson"), QStringLiteral("Make") },
               QStringLiteral("the C/C++ build-system pages sit under Build Systems"));

    const QModelIndex rust = child(model, root, QStringLiteral("Rust"));
    const QModelIndex rustBuild = child(model, rust, QStringLiteral("Build & Run"));
    checkOrder(model, rustBuild,
               { QStringLiteral("Tool Chains"), QStringLiteral("Build Systems"), QStringLiteral("Debugger") },
               QStringLiteral("the Rust tree mirrors the build grouping"));

    const QModelIndex editor = child(model, root, QStringLiteral("Editor"));
    checkOrder(model, editor, { QStringLiteral("C/C++") }, QStringLiteral("the C/C++ editor page sits under Editor"));

    const QModelIndex languageService = child(model, root, QStringLiteral("Language Service"));
    const QModelIndex cppService = child(model, languageService, QStringLiteral("C/C++"));
    checkOrder(model, cppService, { QStringLiteral("clangd") }, QStringLiteral("clangd is grouped by language"));

    const QModelIndex versionControl = child(model, root, QStringLiteral("Version Control"));
    checkOrder(model, versionControl, { QStringLiteral("Git") }, QStringLiteral("Version Control groups the Git page"));

    // Every page-less category has an overview page with a description and links to its
    // direct children.
    const QStringList overviewGroups {
        QStringLiteral("appearance"),
        QStringLiteral("cpp"),
        QStringLiteral("cpp/build"),
        QStringLiteral("cpp/build/systems"),
        QStringLiteral("rust"),
        QStringLiteral("rust/build"),
        QStringLiteral("rust/build/systems"),
        QStringLiteral("lsp"),
        QStringLiteral("lsp/cpp"),
        QStringLiteral("vcs"),
    };
    for (const QString& group : overviewGroups)
    {
        auto* overview = qobject_cast<SuPreferencesOverviewPage*>(preferencesManager->getPage(group));
        check(overview != nullptr, QStringLiteral("%1 has an overview page").arg(group));
        if (!overview)
        {
            continue;
        }
        auto* description = overview->findChild<QLabel*>(QStringLiteral("preferencesOverviewDescription"));
        check(description && !description->text().isEmpty(),
              QStringLiteral("%1 overview has a description").arg(group));
        check(overview->findChild<QLabel*>(QStringLiteral("preferencesOverviewTitle")) == nullptr,
              QStringLiteral("%1 overview leaves the title to the path bar").arg(group));
        auto* links = overview->findChild<QLabel*>(QStringLiteral("preferencesOverviewLinks"));
        check(links && links->text().contains(QStringLiteral("<a ")),
              QStringLiteral("%1 overview lists child links").arg(group));
        check(links && links->contentsMargins().left() >= 16,
              QStringLiteral("%1 overview indents the child links").arg(group));
    }
    check(qobject_cast<SuPreferencesOverviewPage*>(preferencesManager->getPage(QStringLiteral("global"))) == nullptr,
          QStringLiteral("a group with a real page gets no overview"));
    check(widget.selectGroup(QStringLiteral("cpp")), QStringLiteral("the C/C++ category is selectable"));
    settle();
    auto* cppOverview = widget.findChild<SuPreferencesOverviewPage*>();
    check(cppOverview && cppOverview->settingsGroup() == QStringLiteral("cpp"),
          QStringLiteral("selecting the C/C++ category shows its overview"));
    auto* cppLinks =
        cppOverview ? cppOverview->findChild<QLabel*>(QStringLiteral("preferencesOverviewLinks")) : nullptr;
    check(cppLinks && cppLinks->text().contains(QStringLiteral("Build &amp; Run")),
          QStringLiteral("the C/C++ overview links to Build & Run"));

    if (cppLinks)
    {
        QMetaObject::invokeMethod(cppLinks, "linkActivated", Qt::DirectConnection,
                                  Q_ARG(QString, QStringLiteral("cpp/build")));
        settle();
        check(tree->currentIndex().data().toString() == QStringLiteral("Build & Run"),
              QStringLiteral("clicking a child link navigates to its overview"));
        auto* buildOverview = widget.findChild<SuPreferencesOverviewPage*>();
        check(buildOverview && buildOverview->settingsGroup() == QStringLiteral("cpp/build"),
              QStringLiteral("Build & Run shows its own overview"));
        auto* buildLinks =
            buildOverview ? buildOverview->findChild<QLabel*>(QStringLiteral("preferencesOverviewLinks")) : nullptr;
        if (buildLinks)
        {
            QMetaObject::invokeMethod(buildLinks, "linkActivated", Qt::DirectConnection,
                                      Q_ARG(QString, QStringLiteral("cpp/build/toolchains")));
            settle();
            check(tree->currentIndex().data().toString() == QStringLiteral("Tool Chains"),
                  QStringLiteral("clicking a page link navigates to the page"));
        }
    }

    widget.close();
    settle();
    return failures == 0 ? 0 : 1;
}
