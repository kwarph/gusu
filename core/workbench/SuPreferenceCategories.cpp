// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuPreferenceCategories.h"

#include "SuPreferencesOverviewPage.h"

#include <QCoreApplication>
#include <QHash>
#include <QMap>
#include <QSet>
#include <QcwPreferencesManager.h>
#include <QcwPreferencesPage.h>

#include <algorithm>
#include <utility>

QT_BEGIN_NAMESPACE

void registerGusuPreferenceCategories()
{
    const auto category = [](const char* group, const char* label, int order)
    {
        preferencesManager->registerCategory(QString::fromLatin1(group),
                                             QCoreApplication::translate("SuPreferences", label), order);
    };

    // Top level, in product order.
    category("global", "Global", 10);
    category("appearance", "Appearance", 20);
    category("cpp", "C/C++", 30);
    category("rust", "Rust", 40);
    category("editor", "Editor", 50);
    category("lsp", "Language Service", 60);
    category("notification", "Notifications", 70);
    category("vcs", "Version Control", 80);
    category("keys", "Key Bindings", 90);

    category("appearance/editor", "Editor", 10);
    category("appearance/version-control", "Version Control", 20);

    category("cpp/build", "Build & Run", 10);
    category("cpp/build/toolchains", "Tool Chains", 10);
    category("cpp/build/systems", "Build Systems", 20);
    category("cpp/build/systems/cmake", "CMake", 10);
    category("cpp/build/systems/meson", "Meson", 20);
    category("cpp/build/systems/make", "Make", 30);
    category("cpp/build/debugger", "Debugger", 30);
    category("cpp/file-naming", "File Naming", 20);
    category("cpp/file-header", "File Header", 30);
    category("cpp/file-templates", "File Templates", 40);
    category("cpp/outline", "Outline", 50);

    category("rust/build", "Build & Run", 10);
    category("rust/build/toolchains", "Tool Chains", 10);
    category("rust/build/systems", "Build Systems", 20);
    category("rust/build/systems/cargo", "Cargo", 10);
    category("rust/build/debugger", "Debugger", 30);

    category("editor/cpp", "C/C++", 10);

    category("lsp/cpp", "C/C++", 10);
    category("lsp/cpp/clangd", "clangd", 10);
    category("lsp/rust", "Rust", 20);

    category("vcs/git", "Git", 10);
}

namespace
{
QString parentGroup(const QString& group)
{
    const int slash = group.lastIndexOf(QLatin1Char { '/' });
    return slash < 0 ? QString {} : group.left(slash);
}

QString labelFor(const QString& group, const QMap<QString, QcwPreferencesPage*>& pages)
{
    if (auto* page = pages.value(group))
    {
        const QString name = page->name();
        if (!name.isEmpty())
        {
            return name;
        }
    }

    const QString registered = preferencesManager->categoryLabel(group);
    if (!registered.isEmpty())
    {
        return registered;
    }
    return group.section(QLatin1Char { '/' }, -1);
}
} // namespace

QString preferenceOverviewDescription(const QString& group)
{
    static const QHash<QString, const char*> descriptions {
        { QStringLiteral("appearance"),
          QT_TRANSLATE_NOOP("SuPreferences",
                            "Configure the IDE appearance: themes, editor colors and version-control colors.") },
        { QStringLiteral("cpp"),
          QT_TRANSLATE_NOOP(
              "SuPreferences",
              "Configure the C/C++ project: build and run, file naming, file headers, templates and the Outline.") },
        { QStringLiteral("cpp/build"),
          QT_TRANSLATE_NOOP("SuPreferences",
                            "Configure C/C++ build and run: tool chains, build systems and the debugger.") },
        { QStringLiteral("cpp/build/systems"),
          QT_TRANSLATE_NOOP("SuPreferences", "Choose and configure the CMake, Meson or Make build system.") },
        { QStringLiteral("rust"),
          QT_TRANSLATE_NOOP("SuPreferences",
                            "Configure Rust projects: build and run, debugger and language service.") },
        { QStringLiteral("rust/build"),
          QT_TRANSLATE_NOOP("SuPreferences", "Configure Rust build and run: tool chains, Cargo and the debugger.") },
        { QStringLiteral("rust/build/systems"),
          QT_TRANSLATE_NOOP("SuPreferences", "Configure the Cargo build system.") },
        { QStringLiteral("lsp"),
          QT_TRANSLATE_NOOP("SuPreferences", "Configure the language services used by the editors.") },
        { QStringLiteral("lsp/cpp"), QT_TRANSLATE_NOOP("SuPreferences", "Configure the C/C++ language service.") },
        { QStringLiteral("lsp/rust"),
          QT_TRANSLATE_NOOP("SuPreferences", "Configure the Rust language service (rust-analyzer).") },
        { QStringLiteral("vcs"), QT_TRANSLATE_NOOP("SuPreferences", "Configure version control integration.") },
    };

    const auto it = descriptions.constFind(group);
    return it == descriptions.cend() ? QString {} : QCoreApplication::translate("SuPreferences", it.value());
}

void registerGusuPreferenceOverviews()
{
    const QMap<QString, QcwPreferencesPage*> pages = preferencesManager->allPages();

    // Every ancestor of a registered page is a tree row, whether or not it has a page.
    QSet<QString> groups;
    for (const QString& pageGroup : pages.keys())
    {
        for (QString group = pageGroup; !group.isEmpty(); group = parentGroup(group))
        {
            groups.insert(group);
        }
    }

    QMap<QString, QList<QPair<QString, QString>>> children;
    for (const QString& group : std::as_const(groups))
    {
        const QString parent = parentGroup(group);
        if (!parent.isEmpty())
        {
            children[parent].append({ group, labelFor(group, pages) });
        }
    }
    for (auto& list : children)
    {
        std::sort(list.begin(), list.end(),
                  [](const QPair<QString, QString>& left, const QPair<QString, QString>& right)
        {
            const int leftOrder = preferencesManager->categoryOrder(left.first);
            const int rightOrder = preferencesManager->categoryOrder(right.first);
            if (leftOrder != rightOrder)
            {
                return leftOrder < rightOrder;
            }
            return left.first < right.first;
        });
    }

    for (const QString& group : std::as_const(groups))
    {
        if (pages.contains(group))
        {
            continue;
        }

        const QString title = labelFor(group, pages);
        QString description = preferenceOverviewDescription(group);
        if (description.isEmpty())
        {
            description = QCoreApplication::translate("SuPreferences",
                                                      "Configure the %1 settings. Choose one of the pages below.")
                              .arg(title);
        }

        auto* page = new SuPreferencesOverviewPage { group, title, description, children.value(group) };
        if (!preferencesManager->registerPage(page))
        {
            delete page;
        }
    }
}

QT_END_NAMESPACE
