// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// Checks the ids gusu publishes against ../qcw/docs/qcw-id-naming-conventions.md: the concrete
// view/window/perspective types, command and contribution ids, menu target, categories, named
// folders and interface IIDs. The QCW registries only validate the character set; the structure
// is enforced here.

#include "SuBuildActionIds.h"
#include "SuBuildSystem.h"
#include "SuConsoleTypes.h"
#include "SuCppPerspectiveTypes.h"
#include "SuCppViewTypes.h"
#include "SuCppWindowActionIds.h"
#include "SuCppWindowTypes.h"
#include "SuEditorActionIds.h"
#include "SuEditorViewTypes.h"
#include "SuNamedFolders.h"
#include "SuOutlineTypes.h"
#include "SuTypeHierarchyTypes.h"
#include "SuProblemsTypes.h"
#include "SuProjectCreator.h"
#include "SuWindowActionIds.h"
#include "SuWindowCreator.h"

#include <QRegularExpression>
#include <QSet>
#include <QStringList>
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

bool matches(const QRegularExpression& expression, QLatin1String value)
{
    return expression.match(QString { value }).hasMatch();
}

} // namespace

int main()
{
    // <owner>.<TypeName>: exactly one dot, the type name UpperCamelCase.
    const QRegularExpression type { QStringLiteral("^gusu\\.[A-Z][A-Za-z0-9]*$") };
    // [owner/]<MenuPath>/<action>: UpperCamelCase path segments, lowerCamelCase action.
    const QRegularExpression command { QStringLiteral("^([a-z][a-z0-9]*/)?([A-Z][A-Za-z0-9]*/)+[a-z][A-Za-z0-9]*$") };
    const QRegularExpression menu { QStringLiteral("^[A-Z][A-Za-z0-9]*(/[A-Z][A-Za-z0-9]*)*$") };
    // [owner/]<Menu>/<Path>: the application-owned form of a menu target.
    const QRegularExpression ownedMenu { QStringLiteral("^([a-z][a-z0-9]*/)?[A-Z][A-Za-z0-9]*(/[A-Z][A-Za-z0-9]*)*$") };
    const QRegularExpression category { QStringLiteral("^[A-Z][A-Za-z0-9]*$") };
    const QRegularExpression iid { QStringLiteral("^([a-z][a-z0-9]*\\.){2,}[A-Z][A-Za-z0-9]*(/[0-9]+\\.[0-9]+)?$") };

    // Concrete types persisted as view types.
    const QList<QLatin1String> types {
        SuCppViewTypes::ProjectView, SuConsoleTypes::BuildConsole,    SuProblemsTypes::Problems,
        SuOutlineTypes::Outline,     SuTypeHierarchyTypes::View,      SuCppWindowTypes::Window,
        SuCppPerspectiveTypes::Cpp, SuCppPerspectiveTypes::CppDebug, SuEditorViewTypes::MarkdownEditor,
    };
    for (const auto value : types)
    {
        check(matches(type, value), QStringLiteral("type id follows the convention: %1").arg(value));
    }

    check(matches(ownedMenu, SuCppWindowActionIds::BuildMenu),
          QStringLiteral("window menu key follows the convention: %1").arg(SuCppWindowActionIds::BuildMenu));

    // Commands and the contribution that places one.
    const QList<QLatin1String> commands {
        SuWindowActionIds::NewProjectCommand,
        SuBuildActionIds::Configure,
        SuBuildActionIds::Build,
        SuBuildActionIds::Rebuild,
        SuBuildActionIds::Clean,
        SuBuildActionIds::Stop,
        SuBuildActionIds::BuildTarget,
        SuEditorActionIds::GoToDefinition,
        SuEditorActionIds::Completion,
        SuEditorActionIds::TypeHierarchy,
    };
    for (const auto value : commands)
    {
        check(matches(command, value), QStringLiteral("command id follows the convention: %1").arg(value));
    }

    check(matches(command, SuWindowActionIds::NewProjectContribution),
          QStringLiteral("contribution id follows the convention: %1").arg(SuWindowActionIds::NewProjectContribution));
    check(matches(menu, SuWindowActionIds::NewMenu),
          QStringLiteral("menu target follows the convention: %1").arg(SuWindowActionIds::NewMenu));

    // Categories are UpperCamelCase words, not class names.
    const QList<QLatin1String> categories {
        SuProjectCreator::Category,
        SuWindowCreator::Category,
        SuBuildSystem::Category,
    };
    for (const auto value : categories)
    {
        check(matches(category, value), QStringLiteral("category follows the convention: %1").arg(value));
    }

    // The named folder keys are distinct UpperCamelCase words; Editors aliases Central.
    const QList<QLatin1String> folders {
        SuNamedFolders::Central,
        SuNamedFolders::Left,
        SuNamedFolders::Right,
        SuNamedFolders::Bottom,
    };
    QSet<QString> distinctFolders;
    for (const auto value : folders)
    {
        check(matches(category, value), QStringLiteral("named folder follows the convention: %1").arg(value));
        distinctFolders.insert(QString { value });
    }
    check(distinctFolders.size() == folders.size(), QStringLiteral("named folders use distinct keys"));
    check(SuNamedFolders::Editors == SuNamedFolders::Central, QStringLiteral("Editors aliases Central"));

    // Interfaces use the full reverse-DNS form; concrete types never do.
    check(matches(iid, QLatin1String { SuProjectCreator_iid }),
          QStringLiteral("project creator IID is a reverse-DNS interface id: %1").arg(SuProjectCreator_iid));
    check(matches(iid, QLatin1String { SuWindowCreator_iid }),
          QStringLiteral("window creator IID is a reverse-DNS interface id: %1").arg(SuWindowCreator_iid));
    check(matches(iid, QLatin1String { SuBuildSystem_iid }),
          QStringLiteral("build system IID is a reverse-DNS interface id: %1").arg(SuBuildSystem_iid));

    if (failures == 0)
    {
        QTextStream { stdout } << "passed\n";
    }
    return failures == 0 ? 0 : 1;
}
