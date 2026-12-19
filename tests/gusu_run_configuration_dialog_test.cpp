// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// SuRunConfigurationDialog: prefill from the project INI, save on OK, refuse a malformed
// environment line.

#include "SuLaunchConfiguration.h"
#include "SuProject.h"
#include "SuProjectManager.h"
#include "SuRunConfigurationDialog.h"
#include "SuWorkspacePaths.h"
#include "TestProjectCreator.h"

#include <QApplication>
#include <QDialogButtonBox>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSettings>
#include <QTemporaryDir>
#include <QTextStream>
#include <QcwPluginManager.h>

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

void clickOk(QDialog& dialog)
{
    auto* buttons = dialog.findChild<QDialogButtonBox*>();
    if (buttons)
    {
        if (QPushButton* ok = buttons->button(QDialogButtonBox::Ok))
        {
            ok->click();
        }
    }
}
} // namespace

int main(int argc, char** argv)
{
    QApplication app { argc, argv };
    QCoreApplication::setApplicationName(QStringLiteral("gusu-run-configuration-dialog-test"));
    QCoreApplication::setOrganizationName(QStringLiteral("gusu"));
    QCoreApplication::setOrganizationDomain(QStringLiteral("gusu.dev"));

    const QString workspaceName = QStringLiteral("run-configuration-dialog-%1").arg(QCoreApplication::applicationPid());
    QString error;
    check(SuWorkspacePaths::ensure(workspaceName, &error), QStringLiteral("workspace is created: %1").arg(error));

    TestProjectCreator creator;
    check(QcwPluginManager::instance()->registerPlugin(&creator), QStringLiteral("creator is registered"));
    check(SuProjectManager::instance()->initialize(workspaceName, &error),
          QStringLiteral("project manager initializes: %1").arg(error));

    QTemporaryDir temporary;
    const QString location = temporary.path() + QStringLiteral("/project");
    SuProject* project = creator.create(QStringLiteral("project"), location, &error);
    check(project != nullptr, QStringLiteral("project is created: %1").arg(error));
    if (!project)
    {
        return 1;
    }
    check(SuProjectManager::instance()->add(project).first, QStringLiteral("project is added"));

    // The dialog starts from the stored configuration.
    {
        SuLaunchConfiguration stored;
        stored.arguments = { QStringLiteral("--first"), QStringLiteral("two words") };
        stored.workingDirectory = QStringLiteral("/tmp/stored");
        stored.environment.insert(QStringLiteral("MODE"), QStringLiteral("debug"));
        check(stored.save(project, QStringLiteral("app")), QStringLiteral("the initial configuration is saved"));

        SuRunConfigurationDialog dialog { project, QStringLiteral("app") };
        auto* arguments = dialog.findChild<QLineEdit*>(QStringLiteral("runConfigurationArguments"));
        auto* workingDirectory = dialog.findChild<QLineEdit*>(QStringLiteral("runConfigurationWorkingDirectory"));
        auto* environment = dialog.findChild<QPlainTextEdit*>(QStringLiteral("runConfigurationEnvironment"));
        auto* errorLabel = dialog.findChild<QLabel*>(QStringLiteral("runConfigurationError"));
        check(arguments && workingDirectory && environment && errorLabel,
              QStringLiteral("the dialog shows its fields"));
        check(arguments && arguments->text() == QStringLiteral("--first \"two words\""),
              QStringLiteral("the arguments are prefilled with quoting: %1").arg(arguments->text()));
        check(workingDirectory && workingDirectory->text() == QStringLiteral("/tmp/stored"),
              QStringLiteral("the working directory is prefilled"));
        check(environment && environment->toPlainText() == QStringLiteral("MODE=debug"),
              QStringLiteral("the environment is prefilled"));

        arguments->setText(QStringLiteral("--second \"a b\""));
        workingDirectory->setText(QStringLiteral("/tmp/edited"));
        environment->setPlainText(QStringLiteral("MODE=release\nEXTRA=1 2"));
        clickOk(dialog);
        check(dialog.result() == QDialog::Accepted && errorLabel->text().isEmpty(),
              QStringLiteral("OK saves a valid configuration"));

        const SuLaunchConfiguration saved = SuLaunchConfiguration::load(project, QStringLiteral("app"));
        check(saved.arguments ==
                  QStringList { QStringLiteral("--second"), QStringLiteral("a b") },
              QStringLiteral("the edited arguments are stored as a list"));
        check(saved.workingDirectory == QStringLiteral("/tmp/edited") &&
                  saved.environment.value(QStringLiteral("MODE")) == QStringLiteral("release") &&
                  saved.environment.value(QStringLiteral("EXTRA")) == QStringLiteral("1 2"),
              QStringLiteral("the edited directory and environment are stored"));
    }

    // A malformed environment line keeps the dialog open and writes nothing.
    {
        const SuLaunchConfiguration before = SuLaunchConfiguration::load(project, QStringLiteral("app"));
        SuRunConfigurationDialog dialog { project, QStringLiteral("app") };
        auto* environment = dialog.findChild<QPlainTextEdit*>(QStringLiteral("runConfigurationEnvironment"));
        auto* errorLabel = dialog.findChild<QLabel*>(QStringLiteral("runConfigurationError"));
        environment->setPlainText(QStringLiteral("not an assignment"));
        clickOk(dialog);
        check(dialog.result() != QDialog::Accepted && !errorLabel->text().isEmpty(),
              QStringLiteral("a malformed environment line is reported and blocks OK"));
        const SuLaunchConfiguration after = SuLaunchConfiguration::load(project, QStringLiteral("app"));
        check(after.arguments == before.arguments && after.environment == before.environment,
              QStringLiteral("a rejected dialog does not change the stored configuration"));
    }

    if (failures == 0)
    {
        QTextStream { stdout } << "passed\n";
    }
    return failures == 0 ? 0 : 1;
}
