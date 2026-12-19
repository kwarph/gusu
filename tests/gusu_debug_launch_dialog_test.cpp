// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// SuDebugLaunchDialog: field parsing, environment lines and QcwSettings persistence.

#include "SuDebugLaunchDialog.h"

#include <QApplication>
#include <QCheckBox>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QSettings>
#include <QTextStream>

#include <QcwSettings.h>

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
    QCoreApplication::setApplicationName(QStringLiteral("gusu-debug-launch-dialog-test"));
    QCoreApplication::setOrganizationName(QStringLiteral("gusu"));

    QSettings settings = QcwSettings::get();
    settings.remove(QStringLiteral("gusu/debug/launch"));
    settings.sync();

    {
        SuDebugLaunchDialog dialog;
        auto* program = dialog.findChild<QLineEdit*>(QStringLiteral("debugProgram"));
        auto* arguments = dialog.findChild<QLineEdit*>(QStringLiteral("debugArguments"));
        auto* directory = dialog.findChild<QLineEdit*>(QStringLiteral("debugWorkingDirectory"));
        auto* environment = dialog.findChild<QPlainTextEdit*>(QStringLiteral("debugEnvironment"));
        auto* stopOnEntry = dialog.findChild<QCheckBox*>(QStringLiteral("debugStopOnEntry"));
        auto* stopAtMain = dialog.findChild<QCheckBox*>(QStringLiteral("debugStopAtMain"));
        check(program && arguments && directory && environment && stopOnEntry && stopAtMain,
              QStringLiteral("the dialog exposes its fields"));
        check(stopAtMain->isChecked() && !stopOnEntry->isChecked(),
              QStringLiteral("the default is stop at main, not at the loader"));

        program->setText(QStringLiteral("/bin/true"));
        arguments->setText(QStringLiteral("--foo \"bar baz\" -n 3"));
        directory->setText(QStringLiteral("/tmp"));
        environment->setPlainText(QStringLiteral("A=1\nB=two words\n# comment\n"));
        stopOnEntry->setChecked(true);

        const SuDebugLaunchRequest request = dialog.request();
        check(request.program == QStringLiteral("/bin/true"), QStringLiteral("the program is read"));
        check(
            request.arguments == QStringList({ QStringLiteral("--foo"), QStringLiteral("bar baz"), QStringLiteral("-n"),
                                               QStringLiteral("3") }),
            QStringLiteral("arguments are split like a shell: %1").arg(request.arguments.join(QStringLiteral(" | "))));
        check(request.workingDirectory == QStringLiteral("/tmp"), QStringLiteral("the working directory is read"));
        check(request.environment.value(QStringLiteral("A")) == QStringLiteral("1") &&
                  request.environment.value(QStringLiteral("B")) == QStringLiteral("two words"),
              QStringLiteral("environment lines are parsed"));
        check(request.stopOnEntry, QStringLiteral("stopOnEntry is read"));
        check(request.stopAtMain, QStringLiteral("stopAtMain is read"));

        QMetaObject::invokeMethod(&dialog, "accept", Qt::DirectConnection);
        check(dialog.result() == QDialog::Accepted, QStringLiteral("a complete configuration is accepted"));
    }

    {
        SuDebugLaunchDialog reloaded;
        auto* program = reloaded.findChild<QLineEdit*>(QStringLiteral("debugProgram"));
        auto* arguments = reloaded.findChild<QLineEdit*>(QStringLiteral("debugArguments"));
        auto* environment = reloaded.findChild<QPlainTextEdit*>(QStringLiteral("debugEnvironment"));
        check(program && program->text() == QStringLiteral("/bin/true"), QStringLiteral("the program persists"));
        check(arguments && arguments->text().contains(QStringLiteral("bar baz")),
              QStringLiteral("the arguments persist"));
        check(environment && environment->toPlainText().contains(QStringLiteral("A=1")),
              QStringLiteral("the environment persists"));
    }

    if (failures == 0)
    {
        QTextStream { stdout } << "passed\n";
    }
    return failures == 0 ? 0 : 1;
}
