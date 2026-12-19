// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuRunConfigurationDialog.h"

#include "SuLaunchConfiguration.h"
#include "SuProject.h"

#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QVBoxLayout>

QT_BEGIN_NAMESPACE

class SuRunConfigurationDialogPrivate
{
public:
    SuProject* project { nullptr };
    QString targetName;
    QLineEdit* arguments { nullptr };
    QLineEdit* workingDirectory { nullptr };
    QPlainTextEdit* environment { nullptr };
    QLabel* error { nullptr };
};

SuRunConfigurationDialog::SuRunConfigurationDialog(SuProject* project, const QString& targetName, QWidget* parent) :
    QDialog { parent }, impl { new SuRunConfigurationDialogPrivate }
{
    impl->project = project;
    impl->targetName = targetName;

    setObjectName(QStringLiteral("runConfigurationDialog"));
    setWindowTitle(tr("Run Configuration — %1").arg(targetName));

    auto* layout = new QVBoxLayout { this };
    auto* form = new QFormLayout;

    const SuLaunchConfiguration configuration = SuLaunchConfiguration::load(project, targetName);

    impl->arguments = new QLineEdit { this };
    impl->arguments->setObjectName(QStringLiteral("runConfigurationArguments"));
    impl->arguments->setText(suJoinArguments(configuration.arguments));
    impl->arguments->setPlaceholderText(tr("Arguments; quote arguments that contain spaces"));
    form->addRow(tr("Arguments:"), impl->arguments);

    auto* workingRow = new QWidget { this };
    auto* workingLayout = new QHBoxLayout { workingRow };
    workingLayout->setContentsMargins(0, 0, 0, 0);
    impl->workingDirectory = new QLineEdit { workingRow };
    impl->workingDirectory->setObjectName(QStringLiteral("runConfigurationWorkingDirectory"));
    impl->workingDirectory->setText(configuration.workingDirectory);
    impl->workingDirectory->setPlaceholderText(tr("Empty means the project directory"));
    workingLayout->addWidget(impl->workingDirectory, 1);
    auto* browse = new QPushButton { tr("Browse..."), workingRow };
    workingLayout->addWidget(browse);
    form->addRow(tr("Working directory:"), workingRow);

    impl->environment = new QPlainTextEdit { this };
    impl->environment->setObjectName(QStringLiteral("runConfigurationEnvironment"));
    impl->environment->setPlainText(suEnvironmentText(configuration.environment));
    impl->environment->setPlaceholderText(tr("One KEY=VALUE per line; empty uses the environment"));
    impl->environment->setMaximumHeight(120);
    form->addRow(tr("Environment:"), impl->environment);

    layout->addLayout(form);

    impl->error = new QLabel { this };
    impl->error->setObjectName(QStringLiteral("runConfigurationError"));
    impl->error->setWordWrap(true);
    impl->error->setStyleSheet(QStringLiteral("color: #d32f2f;"));
    layout->addWidget(impl->error);
    layout->addStretch(1);

    auto* buttons = new QDialogButtonBox { QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this };
    layout->addWidget(buttons);

    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    connect(browse, &QPushButton::clicked, this, [this]()
    {
        const QString chosen =
            QFileDialog::getExistingDirectory(this, tr("Select Working Directory"), impl->workingDirectory->text());
        if (!chosen.isEmpty())
        {
            impl->workingDirectory->setText(chosen);
        }
    });
    
    adjustSize();
    setFixedWidth(520);
}

SuRunConfigurationDialog::~SuRunConfigurationDialog()
{
    delete impl;
}

void SuRunConfigurationDialog::accept()
{
    SuLaunchConfiguration configuration;
    configuration.arguments = suSplitArguments(impl->arguments->text());
    configuration.workingDirectory = impl->workingDirectory->text().trimmed();
    if (!suParseEnvironmentText(impl->environment->toPlainText(), &configuration.environment))
    {
        impl->error->setText(tr("Environment lines must be KEY=VALUE."));
        return;
    }
    if (!configuration.save(impl->project, impl->targetName))
    {
        impl->error->setText(tr("The run configuration could not be saved."));
        return;
    }
    impl->error->clear();
    QDialog::accept();
}

QT_END_NAMESPACE
