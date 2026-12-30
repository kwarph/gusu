// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuPythonRunConfigurationDialog.h"

#include "SuInterpreterStore.h"
#include "SuLaunchConfiguration.h"
#include "SuProject.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QVBoxLayout>

QT_BEGIN_NAMESPACE

class SuPythonRunConfigurationDialogPrivate
{
public:
    SuProject* project { nullptr };
    SuPythonRunConfiguration configuration;
    QLineEdit* name { nullptr };
    QComboBox* kind { nullptr };
    QWidget* scriptRow { nullptr };
    QLineEdit* scriptPath { nullptr };
    QWidget* moduleRow { nullptr };
    QLineEdit* moduleName { nullptr };
    QLineEdit* arguments { nullptr };
    QLineEdit* workingDirectory { nullptr };
    QPlainTextEdit* environment { nullptr };
    QComboBox* interpreter { nullptr };
    QLabel* error { nullptr };
};

SuPythonRunConfigurationDialog::SuPythonRunConfigurationDialog(SuProject* project,
                                                               const SuPythonRunConfiguration& configuration,
                                                               QWidget* parent) :
    QDialog { parent }, impl { new SuPythonRunConfigurationDialogPrivate }
{
    impl->project = project;
    impl->configuration = configuration;

    setObjectName(QStringLiteral("pythonRunConfigurationDialog"));
    setWindowTitle(configuration.id.isEmpty() ? tr("Python Run Configuration") : tr("Edit Python Run Configuration"));

    auto* layout = new QVBoxLayout { this };
    auto* form = new QFormLayout;

    impl->name = new QLineEdit { configuration.name, this };
    impl->name->setObjectName(QStringLiteral("pythonRunConfigurationName"));
    impl->name->setPlaceholderText(tr("Empty uses the target name"));
    form->addRow(tr("Name:"), impl->name);

    impl->kind = new QComboBox { this };
    impl->kind->setObjectName(QStringLiteral("pythonRunConfigurationKind"));
    impl->kind->addItem(tr("Script"), static_cast<int>(SuPythonRunTargetKind::Script));
    impl->kind->addItem(tr("Module"), static_cast<int>(SuPythonRunTargetKind::Module));
    impl->kind->setCurrentIndex(configuration.kind == SuPythonRunTargetKind::Module ? 1 : 0);
    form->addRow(tr("Target type:"), impl->kind);

    impl->scriptRow = new QWidget { this };
    auto* scriptLayout = new QHBoxLayout { impl->scriptRow };
    scriptLayout->setContentsMargins(0, 0, 0, 0);
    impl->scriptPath = new QLineEdit { configuration.scriptPath, impl->scriptRow };
    impl->scriptPath->setObjectName(QStringLiteral("pythonRunConfigurationScriptPath"));
    scriptLayout->addWidget(impl->scriptPath, 1);
    auto* browseScript = new QPushButton { tr("Browse..."), impl->scriptRow };
    scriptLayout->addWidget(browseScript);
    form->addRow(tr("Script:"), impl->scriptRow);

    impl->moduleRow = new QWidget { this };
    auto* moduleLayout = new QHBoxLayout { impl->moduleRow };
    moduleLayout->setContentsMargins(0, 0, 0, 0);
    impl->moduleName = new QLineEdit { configuration.moduleName, impl->moduleRow };
    impl->moduleName->setObjectName(QStringLiteral("pythonRunConfigurationModuleName"));
    impl->moduleName->setPlaceholderText(tr("For example package.module"));
    moduleLayout->addWidget(impl->moduleName, 1);
    form->addRow(tr("Module:"), impl->moduleRow);

    impl->arguments = new QLineEdit { this };
    impl->arguments->setObjectName(QStringLiteral("pythonRunConfigurationArguments"));
    impl->arguments->setText(suJoinArguments(configuration.arguments));
    impl->arguments->setPlaceholderText(tr("Arguments; quote arguments that contain spaces"));
    form->addRow(tr("Arguments:"), impl->arguments);

    auto* workingRow = new QWidget { this };
    auto* workingLayout = new QHBoxLayout { workingRow };
    workingLayout->setContentsMargins(0, 0, 0, 0);
    impl->workingDirectory = new QLineEdit { workingRow };
    impl->workingDirectory->setObjectName(QStringLiteral("pythonRunConfigurationWorkingDirectory"));
    impl->workingDirectory->setText(configuration.workingDirectory);
    impl->workingDirectory->setPlaceholderText(tr("Empty means the project directory"));
    workingLayout->addWidget(impl->workingDirectory, 1);
    auto* browseWorking = new QPushButton { tr("Browse..."), workingRow };
    workingLayout->addWidget(browseWorking);
    form->addRow(tr("Working directory:"), workingRow);

    impl->environment = new QPlainTextEdit { this };
    impl->environment->setObjectName(QStringLiteral("pythonRunConfigurationEnvironment"));
    impl->environment->setPlainText(suEnvironmentText(configuration.environment));
    impl->environment->setPlaceholderText(tr("One KEY=VALUE per line; empty uses the environment"));
    impl->environment->setMaximumHeight(120);
    form->addRow(tr("Environment:"), impl->environment);

    impl->interpreter = new QComboBox { this };
    impl->interpreter->setObjectName(QStringLiteral("pythonRunConfigurationInterpreter"));
    impl->interpreter->addItem(tr("Project interpreter"), QString());
    bool selectedFound = configuration.interpreterId.isEmpty();
    for (const SuInterpreterEntry& entry : SuInterpreterStore::entries(QStringLiteral("python")))
    {
        impl->interpreter->addItem(entry.name, entry.id);
        selectedFound = selectedFound || entry.id == configuration.interpreterId;
    }
    if (!selectedFound)
    {
        impl->interpreter->addItem(tr("Missing interpreter"), configuration.interpreterId);
    }
    impl->interpreter->setCurrentIndex(qMax(0, impl->interpreter->findData(configuration.interpreterId)));
    form->addRow(tr("Interpreter:"), impl->interpreter);

    layout->addLayout(form);

    impl->error = new QLabel { this };
    impl->error->setObjectName(QStringLiteral("pythonRunConfigurationError"));
    impl->error->setWordWrap(true);
    impl->error->setStyleSheet(QStringLiteral("color: #d32f2f;"));
    layout->addWidget(impl->error);
    layout->addStretch(1);

    auto* buttons = new QDialogButtonBox { QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this };
    layout->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    connect(impl->kind, &QComboBox::currentIndexChanged, this, [this](int index)
    {
        const bool script = index == 0;
        impl->scriptRow->setEnabled(script);
        impl->moduleRow->setEnabled(!script);
    });
    impl->scriptRow->setEnabled(configuration.kind == SuPythonRunTargetKind::Script);
    impl->moduleRow->setEnabled(configuration.kind == SuPythonRunTargetKind::Module);

    connect(browseScript, &QPushButton::clicked, this, [this]()
    {
        const QString chosen = QFileDialog::getOpenFileName(this, tr("Select Python Script"), impl->scriptPath->text(),
                                                            tr("Python Files (*.py *.pyi);;All Files (*)"));
        if (!chosen.isEmpty())
        {
            impl->scriptPath->setText(chosen);
        }
    });
    connect(browseWorking, &QPushButton::clicked, this, [this]()
    {
        const QString start = impl->workingDirectory->text().isEmpty() && impl->project ?
                                  impl->project->location() :
                                  impl->workingDirectory->text();
        const QString chosen = QFileDialog::getExistingDirectory(this, tr("Select Working Directory"), start);
        if (!chosen.isEmpty())
        {
            impl->workingDirectory->setText(chosen);
        }
    });

    adjustSize();
    setFixedWidth(560);
}

SuPythonRunConfigurationDialog::~SuPythonRunConfigurationDialog()
{
    delete impl;
}

SuPythonRunConfiguration SuPythonRunConfigurationDialog::configuration() const
{
    return impl->configuration;
}

void SuPythonRunConfigurationDialog::accept()
{
    SuPythonRunConfiguration next = impl->configuration;
    next.name = impl->name->text().trimmed();
    next.kind = impl->kind->currentData().toInt() == static_cast<int>(SuPythonRunTargetKind::Module) ?
                    SuPythonRunTargetKind::Module :
                    SuPythonRunTargetKind::Script;
    next.interpreterId = impl->interpreter->currentData().toString();
    next.arguments = suSplitArguments(impl->arguments->text());

    const QDir projectRoot { impl->project ? impl->project->location() : QString() };
    const auto resolvePath = [&projectRoot](const QString& text)
    {
        const QString trimmed = text.trimmed();
        if (trimmed.isEmpty() || QDir::isAbsolutePath(trimmed) || projectRoot.path().isEmpty())
        {
            return trimmed;
        }
        return QDir::cleanPath(projectRoot.filePath(trimmed));
    };

    next.scriptPath = next.isScript() ? resolvePath(impl->scriptPath->text()) : QString();
    next.moduleName = next.isScript() ? QString() : impl->moduleName->text().trimmed();
    next.workingDirectory = resolvePath(impl->workingDirectory->text());

    if (!suParseEnvironmentText(impl->environment->toPlainText(), &next.environment))
    {
        impl->error->setText(tr("Environment lines must be KEY=VALUE."));
        return;
    }
    if (!next.workingDirectory.isEmpty() && !QFileInfo { next.workingDirectory }.isDir())
    {
        impl->error->setText(tr("The working directory does not exist: %1").arg(next.workingDirectory));
        return;
    }

    QString error;
    if (!next.isValid(&error))
    {
        impl->error->setText(error);
        return;
    }
    if (next.name.isEmpty())
    {
        next.name = next.isScript() ? QFileInfo { next.scriptPath }.fileName() : next.moduleName;
    }

    impl->configuration = next;
    impl->error->clear();
    QDialog::accept();
}

QT_END_NAMESPACE
