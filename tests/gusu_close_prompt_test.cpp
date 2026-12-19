// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// Closing the workbench with one modified editor asks exactly once: the window and its tab
// folder share the same close sequence and must not prompt twice.

#include "SuTextEditor.h"
#include "SuWindow.h"

#include <QApplication>
#include <QFile>
#include <QMessageBox>
#include <QTemporaryDir>
#include <QTextCursor>
#include <QTextStream>
#include <QTimer>

#include <QcwTabFolder.h>
#include <QcwWorkbench.h>
#include <QcwWindow.h>

#include <cstdio>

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

class TestWorkbench : public QcwWorkbench
{
public:
    QcwWindow* createWindow() override
    {
        return new SuWindow;
    }
};

int visibleMessageBoxes()
{
    int count = 0;
    for (QWidget* widget : QApplication::topLevelWidgets())
    {
        if (auto* box = qobject_cast<QMessageBox*>(widget); box && box->isVisible())
        {
            ++count;
        }
    }
    return count;
}
} // namespace

int main(int argc, char** argv)
{
    QTemporaryDir dataHome;
    qputenv("XDG_DATA_HOME", dataHome.path().toUtf8());
    QApplication app { argc, argv };

    QTemporaryDir directory;
    const QString filePath = directory.path() + QStringLiteral("/dirty.txt");
    QFile file { filePath };
    check(file.open(QIODevice::WriteOnly) && file.write("hello\n") > 0,
          QStringLiteral("the fixture is written"));
    file.close();

    TestWorkbench workbench;
    if (!workbench.initialize(QStringLiteral("gusu-close-prompt-test"), QStringLiteral("Close Prompt Test"),
                              QStringLiteral("gusu.org"), QStringLiteral("gusu"), QStringLiteral("1.0.0"),
                              true, false))
    {
        QTextStream { stderr } << "FAIL: workbench initialize\n";
        return 1;
    }

    check(workbench.start(), QStringLiteral("the workbench starts"));

    QcwWindow* window = nullptr;
    for (QWidget* widget : QApplication::topLevelWidgets())
    {
        if (auto* candidate = qobject_cast<QcwWindow*>(widget); candidate && candidate->isWindow())
        {
            window = candidate;
            break;
        }
    }
    check(window != nullptr, QStringLiteral("a window is open"));
    if (!window)
    {
        return 1;
    }

    auto* editor = new SuTextEditor;
    editor->openPath(filePath);
    window->sharedFolder()->addTab(editor, editor->windowTitle());
    QTextCursor cursor { editor->document() };
    cursor.movePosition(QTextCursor::End);
    cursor.insertText(QStringLiteral("dirty\n"));
    check(editor->isModified(), QStringLiteral("the editor is modified"));

    int boxes = 0;
    int lastBoxCount = 0;
    QTimer answer;
    answer.setInterval(20);
    QObject::connect(&answer, &QTimer::timeout, &app, [&]()
    {
        const int current = visibleMessageBoxes();
        if (current > lastBoxCount)
        {
            boxes += current - lastBoxCount;
        }
        lastBoxCount = current;

        for (QWidget* widget : QApplication::topLevelWidgets())
        {
            if (auto* box = qobject_cast<QMessageBox*>(widget); box && box->isVisible())
            {
                box->done(QMessageBox::Discard);
            }
        }
    });
    answer.start();

    QTimer::singleShot(100, &app, &QCoreApplication::quit);
    QTimer::singleShot(5000, &app, [&]()
    {
        QTextStream { stderr } << "FAIL: the quit did not finish\n";
        app.exit(2);
    });

    app.exec();
    check(boxes == 1, QStringLiteral("closing the workbench prompts for the modified editor once (got %1)").arg(boxes));

    return failures == 0 ? 0 : 1;
}
