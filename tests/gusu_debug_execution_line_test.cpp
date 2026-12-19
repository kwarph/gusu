// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// The editor's debug execution marker: decoration, gutter mark and clearing.

#include "SuEditor.h"
#include "SuPlainTextViewer.h"
#include "SuTextEditor.h"

#include <QApplication>
#include <QFile>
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
} // namespace

int main(int argc, char** argv)
{
    QApplication app { argc, argv };
    QCoreApplication::setApplicationName(QStringLiteral("gusu-debug-execution-line-test"));
    QCoreApplication::setOrganizationName(QStringLiteral("gusu"));

    QTemporaryDir directory;
    const QString path = directory.path() + QStringLiteral("/main.cpp");
    QFile file { path };
    check(file.open(QIODevice::WriteOnly | QIODevice::Truncate), QStringLiteral("the source file opens"));
    file.write("int main()\n{\n    int value = 1;\n    return value;\n}\n");
    file.close();

    SuTextEditor editor;
    editor.openPath(path);
    auto* viewer = editor.findChild<SuPlainTextViewer*>();
    check(viewer != nullptr, QStringLiteral("the editor creates a viewer"));
    if (viewer)
    {
        editor.setDebugExecutionLine(3);
        const QList<SuTextDecoration> decorations = viewer->decorations(QStringLiteral("debugExecution"));
        check(decorations.size() == 1 && decorations.first().fullWidth,
              QStringLiteral("the execution line gets a full-width decoration"));
        const QList<SuGutterMark> marks = viewer->gutterMarks(QStringLiteral("debugExecution"));
        check(marks.size() == 1 && marks.first().block == 2,
              QStringLiteral("the execution line gets a gutter mark on block 3"));
        check(marks.first().icon == QStringLiteral("debug-stackframe-active"),
              QStringLiteral("the gutter uses the execution-pointer icon"));

        editor.clearDebugExecutionLine();
        check(viewer->decorations(QStringLiteral("debugExecution")).isEmpty() &&
                  viewer->gutterMarks(QStringLiteral("debugExecution")).isEmpty(),
              QStringLiteral("clearing removes the execution marker"));

        editor.setDebugExecutionLine(100);
        check(viewer->decorations(QStringLiteral("debugExecution")).isEmpty(),
              QStringLiteral("an out-of-range line leaves no marker"));
    }

    if (failures == 0)
    {
        QTextStream { stdout } << "passed\n";
    }
    return failures == 0 ? 0 : 1;
}
