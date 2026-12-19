// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// SuBreakpointManager: workspace-level breakpoints, normalized paths, toggle semantics and
// QcwSettings persistence.

#include "SuBreakpointManager.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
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
    QCoreApplication app { argc, argv };
    QCoreApplication::setApplicationName(QStringLiteral("gusu-breakpoint-manager-test"));
    QCoreApplication::setOrganizationName(QStringLiteral("gusu"));

    const QString path = QStringLiteral("/tmp/gusu-breakpoints/main.cpp");
    const QString otherPath = QStringLiteral("/tmp/gusu-breakpoints/other.cpp");
    const QString normalized = QDir::cleanPath(QFileInfo { path }.absoluteFilePath());

    {
        SuBreakpointManager manager;
        manager.clear();
        check(manager.isEmpty(), QStringLiteral("a cleared manager is empty"));

        bool added = false;
        bool changed = false;
        QObject::connect(&manager, &SuBreakpointManager::breakpointAdded, &manager, [&added](const SuBreakpoint&)
        {
            added = true;
        });
        QObject::connect(&manager, &SuBreakpointManager::changed, &manager, [&changed]()
        {
            changed = true;
        });

        const QString id = manager.addBreakpoint(path, 12, QStringLiteral("x > 0"), QStringLiteral(">= 2"),
                                                 QStringLiteral("  int value = 0;  "));
        check(!id.isEmpty() && added && changed, QStringLiteral("adding a breakpoint emits the signals"));
        check(manager.breakpoints().size() == 1, QStringLiteral("one breakpoint is stored"));
        check(manager.breakpoints().first().path == normalized, QStringLiteral("the path is absolute and cleaned"));
        check(manager.breakpoints().first().condition == QStringLiteral("x > 0") &&
                  manager.breakpoints().first().hitCondition == QStringLiteral(">= 2"),
              QStringLiteral("conditions are stored"));
        check(manager.breakpoints().first().anchorText == QStringLiteral("int value = 0;"),
              QStringLiteral("anchor text is trimmed and stored"));
        check(manager.contains(path, 12), QStringLiteral("contains uses the normalized path"));
        check(manager.addBreakpoint(path, 12) == id, QStringLiteral("a duplicate returns the existing id"));
        check(manager.breakpoints().size() == 1, QStringLiteral("a duplicate is not stored twice"));

        check(manager.setEnabled(id, false) && !manager.breakpoints().first().enabled,
              QStringLiteral("setEnabled updates a breakpoint"));
        check(manager.setConditions(id, QString(), QStringLiteral("== 3")) &&
                  manager.breakpoints().first().hitCondition == QStringLiteral("== 3"),
              QStringLiteral("setConditions updates the hit condition"));

        check(manager.addBreakpoint(otherPath, 3).isEmpty() == false,
              QStringLiteral("a breakpoint on another file is accepted"));
        check(manager.breakpointsForPath(path).size() == 1, QStringLiteral("breakpointsForPath filters by file"));
        check(manager.breakpointsForPath(otherPath).size() == 1,
              QStringLiteral("the second file has its own breakpoint"));
    }

    {
        SuBreakpointManager reloaded;
        check(reloaded.breakpoints().size() == 2, QStringLiteral("breakpoints persist across manager instances"));
        const QList<SuBreakpoint> forPath = reloaded.breakpointsForPath(path);
        check(forPath.size() == 1 && !forPath.first().enabled && forPath.first().line == 12,
              QStringLiteral("the disabled state and line survive persistence"));
        check(forPath.first().hitCondition == QStringLiteral("== 3"),
              QStringLiteral("the hit condition survives persistence"));
        check(forPath.first().anchorText == QStringLiteral("int value = 0;"),
              QStringLiteral("the anchor text survives persistence"));
    }

    {
        SuBreakpointManager manager;
        const QString id = manager.toggleBreakpoint(path, 30);
        check(!id.isEmpty() && manager.contains(path, 30), QStringLiteral("toggle adds an absent breakpoint"));
        check(manager.toggleBreakpoint(path, 30).isEmpty() && !manager.contains(path, 30),
              QStringLiteral("toggling the same line removes it"));

        const QString movedId = manager.addBreakpoint(path, 40, {}, {}, QStringLiteral("call();"));
        check(manager.setLine(movedId, 44, QStringLiteral("call();")), QStringLiteral("setLine moves a breakpoint"));
        const auto byId = [&manager](const QString& id)
        {
            for (const SuBreakpoint& breakpoint : manager.breakpoints())
            {
                if (breakpoint.id == id)
                {
                    return breakpoint;
                }
            }
            return SuBreakpoint {};
        };
        check(byId(movedId).line == 44, QStringLiteral("the moved line is stored"));
        manager.setAnchorText(movedId, QStringLiteral("call(1);"));
        check(byId(movedId).anchorText == QStringLiteral("call(1);"),
              QStringLiteral("setAnchorText refreshes the snapshot without moving"));
        check(manager.removeBreakpoint(QStringLiteral("missing")) == false,
              QStringLiteral("removing an unknown id is refused"));
        manager.clear();
        check(manager.isEmpty(), QStringLiteral("clear removes every breakpoint"));
        SuBreakpointManager afterClear;
        check(afterClear.isEmpty(), QStringLiteral("clear is persisted"));
    }

    if (failures == 0)
    {
        QTextStream { stdout } << "passed\n";
    }
    return failures == 0 ? 0 : 1;
}
