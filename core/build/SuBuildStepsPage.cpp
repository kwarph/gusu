// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuBuildStepsPage.h"

#include "SuBuildService.h"
#include "SuBuildSteps.h"
#include "SuProject.h"
#include "SuServices.h"

#include <QAction>
#include <QComboBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QPlainTextEdit>
#include <QProcess>
#include <QPushButton>
#include <QSettings>
#include <QSignalBlocker>
#include <QTabWidget>
#include <QVBoxLayout>

QT_BEGIN_NAMESPACE

namespace
{
QString environmentText(const QMap<QString, QString>& environment)
{
    QStringList lines;
    for (auto it = environment.cbegin(); it != environment.cend(); ++it)
    {
        lines.append(QStringLiteral("%1=%2").arg(it.key(), it.value()));
    }
    return lines.join(QLatin1Char { '\n' });
}

bool parseEnvironmentText(const QString& text, QMap<QString, QString>* environment)
{
    environment->clear();
    for (const QString& raw : text.split(QLatin1Char { '\n' }))
    {
        const QString line = raw.trimmed();
        if (line.isEmpty() || line.startsWith(QLatin1Char { '#' }))
        {
            continue;
        }
        const int equal = line.indexOf(QLatin1Char { '=' });
        if (equal <= 0)
        {
            return false;
        }
        environment->insert(line.left(equal).trimmed(), line.mid(equal + 1));
    }
    return true;
}

/// Formats arguments for one editable line; QProcess::splitCommand() is the inverse.
QString formatArguments(const QStringList& arguments)
{
    QStringList formatted;
    for (const QString& argument : arguments)
    {
        if (argument.isEmpty() || argument.contains(QLatin1Char { ' ' }) || argument.contains(QLatin1Char { '"' }))
        {
            QString escaped = argument;
            escaped.replace(QLatin1Char { '"' }, QStringLiteral("\\\""));
            formatted.append(QStringLiteral("\"%1\"").arg(escaped));
        }
        else
        {
            formatted.append(argument);
        }
    }
    return formatted.join(QLatin1Char { ' ' });
}
} // namespace

class SuBuildStepsPagePrivate
{
public:
    SuBuildStepsPagePrivate(SuBuildStepsPage* interface, const QString& group) :
        owner { interface }, group { group }
    {
    }

    SuBuildService* service() const
    {
        return SuServices::get<SuBuildService>();
    }

    void buildUi();
    void refreshConfigurations();
    void loadConfiguration();
    void readSteps();
    void writeSteps();
    void refreshList(int tab, int selectedRow = -1);
    void refreshAllLists();
    void updateRow(int tab, int row);
    void populateDetails();
    void retranslateUi();
    void updateButtons();
    void applyDetails();
    void configurationChanged();
    void enabledToggled(QListWidgetItem* item);
    void addCustomStep();
    void removeSelected();
    void moveSelected(int delta);
    QString rowText(int tab, const SuBuildStep& step) const;
    QString systemNoteText(int tab) const;
    QString activeConfigurationId() const;
    QString stepsKey() const;
    int currentTab() const;
    QListWidget* listForTab(int tab) const;
    QList<SuBuildStep>* stepsForTab(int tab);
    SuBuildAction actionForTab(int tab) const;
    QString actionLabel(int tab) const;
    QString actionToken(int tab) const;
    QStringList previewForTab(int tab) const;

    SuBuildStepsPage* owner;
    QString group;
    QString projectName;
    QString projectDirectory;
    QString configurationId;
    SuBuildSteps steps;
    /// One preview per tab, resolved once per configuration load.
    QList<QStringList> previews;

    QComboBox* configuration { nullptr };
    QLabel* configurationLabel { nullptr };
    QTabWidget* tabs { nullptr };
    QList<QListWidget*> lists;
    QPushButton* addButton { nullptr };
    QAction* addCustomAction { nullptr };
    QPushButton* removeButton { nullptr };
    QPushButton* upButton { nullptr };
    QPushButton* downButton { nullptr };
    QGroupBox* detailsGroup { nullptr };
    QWidget* detailsForm { nullptr };
    QLabel* nameLabel { nullptr };
    QLabel* commandLabel { nullptr };
    QLabel* argumentsLabel { nullptr };
    QLabel* workingDirectoryLabel { nullptr };
    QLabel* environmentLabel { nullptr };
    QPushButton* browseCommandButton { nullptr };
    QPushButton* browseWorkingButton { nullptr };
    QLabel* systemNote { nullptr };
    QLineEdit* nameEdit { nullptr };
    QLineEdit* commandEdit { nullptr };
    QLineEdit* argumentsEdit { nullptr };
    QLineEdit* workingDirectoryEdit { nullptr };
    QPlainTextEdit* environmentEdit { nullptr };
    QLabel* environmentError { nullptr };
    bool loading { false };
};

SuBuildAction SuBuildStepsPagePrivate::actionForTab(int tab) const
{
    switch (tab)
    {
    case 0:
        return SuBuildAction::Configure;
    case 1:
        return SuBuildAction::Build;
    case 2:
        return SuBuildAction::Install;
    default:
        return SuBuildAction::Clean;
    }
}

QString SuBuildStepsPagePrivate::actionLabel(int tab) const
{
    switch (actionForTab(tab))
    {
    case SuBuildAction::Configure:
        return SuBuildStepsPage::tr("Configure");
    case SuBuildAction::Build:
    case SuBuildAction::Rebuild:
        return SuBuildStepsPage::tr("Build");
    case SuBuildAction::Install:
        return SuBuildStepsPage::tr("Install");
    case SuBuildAction::Clean:
        break;
    }
    return SuBuildStepsPage::tr("Clean");
}

QString SuBuildStepsPagePrivate::actionToken(int tab) const
{
    switch (actionForTab(tab))
    {
    case SuBuildAction::Configure:
        return QStringLiteral("configure");
    case SuBuildAction::Build:
    case SuBuildAction::Rebuild:
        return QStringLiteral("build");
    case SuBuildAction::Install:
        return QStringLiteral("install");
    case SuBuildAction::Clean:
        break;
    }
    return QStringLiteral("clean");
}

QListWidget* SuBuildStepsPagePrivate::listForTab(int tab) const
{
    return tab >= 0 && tab < lists.size() ? lists.at(tab) : nullptr;
}

QList<SuBuildStep>* SuBuildStepsPagePrivate::stepsForTab(int tab)
{
    if (tab < 0 || tab >= 4)
    {
        return nullptr;
    }
    return &suStepsForAction(steps, actionForTab(tab));
}

QStringList SuBuildStepsPagePrivate::previewForTab(int tab) const
{
    return tab >= 0 && tab < previews.size() ? previews.at(tab) : QStringList {};
}

int SuBuildStepsPagePrivate::currentTab() const
{
    return tabs ? tabs->currentIndex() : -1;
}

void SuBuildStepsPagePrivate::buildUi()
{
    auto* layout = new QVBoxLayout { owner };

    auto* configurationRow = new QHBoxLayout;
    configurationLabel = new QLabel { SuBuildStepsPage::tr("Active build configuration:"), owner };
    configurationRow->addWidget(configurationLabel);
    configuration = new QComboBox { owner };
    configuration->setObjectName(QStringLiteral("buildStepsConfiguration"));
    configuration->setToolTip(
        SuBuildStepsPage::tr("Steps are stored per configuration; the selected one becomes the project's active "
                             "configuration."));
    configurationRow->addWidget(configuration, 1);
    layout->addLayout(configurationRow);

    tabs = new QTabWidget { owner };
    tabs->setObjectName(QStringLiteral("buildStepsTabs"));
    for (int tab = 0; tab < 4; ++tab)
    {
        auto* list = new QListWidget { tabs };
        list->setFrameShape(QFrame::NoFrame);
        list->setObjectName(QStringLiteral("buildStepsList_%1").arg(actionToken(tab)));
        list->setMinimumHeight(120);
        list->setToolTip(SuBuildStepsPage::tr("Steps run in this order. The first entry is the build system's own "
                                              "command for this action."));
        tabs->addTab(list, actionLabel(tab));
        lists.append(list);
    }
    layout->addWidget(tabs);

    auto* buttons = new QHBoxLayout;
    // All action buttons are plain push buttons; the menu only adds the step kinds.
    addButton = new QPushButton { SuBuildStepsPage::tr("Add Step"), owner };
    addButton->setObjectName(QStringLiteral("buildStepsAdd"));
    auto* addMenu = new QMenu { addButton };
    addCustomAction = addMenu->addAction(SuBuildStepsPage::tr("Custom Process Step"));
    addCustomAction->setObjectName(QStringLiteral("buildStepsAddCustom"));
    addButton->setMenu(addMenu);
    buttons->addWidget(addButton);

    removeButton = new QPushButton { SuBuildStepsPage::tr("Remove"), owner };
    removeButton->setObjectName(QStringLiteral("buildStepsRemove"));
    buttons->addWidget(removeButton);

    upButton = new QPushButton { SuBuildStepsPage::tr("Move Up"), owner };
    upButton->setObjectName(QStringLiteral("buildStepsUp"));
    buttons->addWidget(upButton);

    downButton = new QPushButton { SuBuildStepsPage::tr("Move Down"), owner };
    downButton->setObjectName(QStringLiteral("buildStepsDown"));
    buttons->addWidget(downButton);

    buttons->addStretch(1);
    layout->addLayout(buttons);

    detailsGroup = new QGroupBox { SuBuildStepsPage::tr("Step Details"), owner };
    detailsGroup->setObjectName(QStringLiteral("buildStepDetails"));
    auto* detailsLayout = new QVBoxLayout { detailsGroup };

    systemNote = new QLabel { detailsGroup };
    systemNote->setObjectName(QStringLiteral("buildStepSystemNote"));
    systemNote->setWordWrap(true);
    detailsLayout->addWidget(systemNote);

    detailsForm = new QWidget { detailsGroup };
    auto* form = new QFormLayout { detailsForm };
    form->setContentsMargins(0, 0, 0, 0);

    nameEdit = new QLineEdit { detailsForm };
    nameEdit->setObjectName(QStringLiteral("buildStepName"));
    nameEdit->setPlaceholderText(SuBuildStepsPage::tr("Shown in the step list; empty uses the command"));
    nameLabel = new QLabel { detailsForm };
    form->addRow(nameLabel, nameEdit);

    auto* commandRow = new QWidget { detailsForm };
    auto* commandLayout = new QHBoxLayout { commandRow };
    commandLayout->setContentsMargins(0, 0, 0, 0);
    commandEdit = new QLineEdit { commandRow };
    commandEdit->setObjectName(QStringLiteral("buildStepCommand"));
    commandEdit->setPlaceholderText(SuBuildStepsPage::tr("Executable to run"));
    commandLayout->addWidget(commandEdit, 1);
    browseCommandButton = new QPushButton { SuBuildStepsPage::tr("Browse..."), commandRow };
    commandLayout->addWidget(browseCommandButton);
    commandLabel = new QLabel { detailsForm };
    form->addRow(commandLabel, commandRow);

    argumentsEdit = new QLineEdit { detailsForm };
    argumentsEdit->setObjectName(QStringLiteral("buildStepArguments"));
    argumentsEdit->setPlaceholderText(SuBuildStepsPage::tr("Passed verbatim; quote arguments that contain spaces"));
    argumentsLabel = new QLabel { detailsForm };
    form->addRow(argumentsLabel, argumentsEdit);

    auto* workingRow = new QWidget { detailsForm };
    auto* workingLayout = new QHBoxLayout { workingRow };
    workingLayout->setContentsMargins(0, 0, 0, 0);
    workingDirectoryEdit = new QLineEdit { workingRow };
    workingDirectoryEdit->setObjectName(QStringLiteral("buildStepWorkingDirectory"));
    workingDirectoryEdit->setPlaceholderText(SuBuildStepsPage::tr("Empty means the project directory"));
    workingLayout->addWidget(workingDirectoryEdit, 1);
    browseWorkingButton = new QPushButton { SuBuildStepsPage::tr("Browse..."), workingRow };
    workingLayout->addWidget(browseWorkingButton);
    workingDirectoryLabel = new QLabel { detailsForm };
    form->addRow(workingDirectoryLabel, workingRow);

    environmentEdit = new QPlainTextEdit { detailsForm };
    environmentEdit->setObjectName(QStringLiteral("buildStepEnvironment"));
    environmentEdit->setPlaceholderText(
        SuBuildStepsPage::tr("One KEY=VALUE per line; empty uses the build environment"));
    environmentEdit->setMaximumHeight(90);
    environmentLabel = new QLabel { detailsForm };
    form->addRow(environmentLabel, environmentEdit);

    environmentError = new QLabel { detailsForm };
    environmentError->setObjectName(QStringLiteral("buildStepEnvironmentError"));
    environmentError->setWordWrap(true);
    environmentError->setStyleSheet(QStringLiteral("color: #d32f2f;"));
    form->addRow(environmentError);

    detailsLayout->addWidget(detailsForm);
    layout->addWidget(detailsGroup);
    layout->addStretch(1);

    QObject::connect(configuration, &QComboBox::currentIndexChanged, owner, [this](int)
    {
        configurationChanged();
    });
    QObject::connect(tabs, &QTabWidget::currentChanged, owner, [this](int)
    {
        updateButtons();
        populateDetails();
    });
    for (QListWidget* list : std::as_const(lists))
    {
        QObject::connect(list, &QListWidget::currentRowChanged, owner, [this, list](int)
        {
            if (list == listForTab(currentTab()))
            {
                populateDetails();
            }
        });
        QObject::connect(list, &QListWidget::itemChanged, owner, [this](QListWidgetItem* item)
        {
            enabledToggled(item);
        });
    }
    QObject::connect(addCustomAction, &QAction::triggered, owner, [this]()
    {
        addCustomStep();
    });
    QObject::connect(removeButton, &QPushButton::clicked, owner, [this]()
    {
        removeSelected();
    });
    QObject::connect(upButton, &QPushButton::clicked, owner, [this]()
    {
        moveSelected(-1);
    });
    QObject::connect(downButton, &QPushButton::clicked, owner, [this]()
    {
        moveSelected(1);
    });
    QObject::connect(browseCommandButton, &QPushButton::clicked, owner, [this]()
    {
        const QString chosen = QFileDialog::getOpenFileName(owner, SuBuildStepsPage::tr("Select Command"),
                                                            commandEdit->text());
        if (!chosen.isEmpty())
        {
            commandEdit->setText(chosen);
        }
    });
    QObject::connect(browseWorkingButton, &QPushButton::clicked, owner, [this]()
    {
        const QString chosen = QFileDialog::getExistingDirectory(owner, SuBuildStepsPage::tr("Select Working Directory"),
                                                                 workingDirectoryEdit->text());
        if (!chosen.isEmpty())
        {
            workingDirectoryEdit->setText(chosen);
        }
    });
    for (QLineEdit* edit : { nameEdit, commandEdit, argumentsEdit, workingDirectoryEdit })
    {
        QObject::connect(edit, &QLineEdit::textChanged, owner, [this](const QString&)
        {
            applyDetails();
        });
    }
    QObject::connect(environmentEdit, &QPlainTextEdit::textChanged, owner, [this]()
    {
        applyDetails();
    });

    updateButtons();
}

QString SuBuildStepsPagePrivate::activeConfigurationId() const
{
    const QSettings store = owner->settings();
    QString active = store.value(QStringLiteral("build/activeConfiguration")).toString().trimmed();
    if (active.isEmpty())
    {
        active = store.value(QStringLiteral("build/buildType")).toString().trimmed();
    }
    return active.isEmpty() ? QStringLiteral("debug") : active.toLower();
}

QString SuBuildStepsPagePrivate::stepsKey() const
{
    return QStringLiteral("build/configuration/%1/steps").arg(configurationId);
}

void SuBuildStepsPagePrivate::refreshConfigurations()
{
    const QSignalBlocker blocker { configuration };
    configuration->clear();

    QList<SuBuildConfiguration> configurations;
    if (auto* buildService = service(); buildService && !projectName.isEmpty())
    {
        QString error;
        configurations = buildService->configurationsForProject(projectName, &error);
    }
    for (const SuBuildConfiguration& configurationEntry : configurations)
    {
        const QString label = configurationEntry.displayName.isEmpty() ?
                                  SuBuildArtifact::configurationLabelFor(configurationEntry.id) :
                                  configurationEntry.displayName;
        configuration->addItem(label, configurationEntry.id);
    }
    if (configuration->count() == 0)
    {
        configuration->addItem(SuBuildArtifact::configurationLabelFor(configurationId), configurationId);
    }

    const int index = configuration->findData(configurationId);
    configuration->setCurrentIndex(index >= 0 ? index : 0);
}

void SuBuildStepsPagePrivate::loadConfiguration()
{
    previews.clear();
    if (auto* buildService = service(); buildService && !projectName.isEmpty())
    {
        for (int tab = 0; tab < 4; ++tab)
        {
            QString error;
            previews.append(buildService->buildCommandPreview(projectName, configurationId, actionForTab(tab), &error));
        }
    }
    if (previews.isEmpty())
    {
        previews = { QStringList {}, QStringList {}, QStringList {}, QStringList {} };
    }
    readSteps();
    refreshAllLists();
    populateDetails();
}

void SuBuildStepsPagePrivate::readSteps()
{
    const QVariant stored = owner->settings().value(stepsKey());
    steps = stored.isValid() ? suBuildStepsFromJson(stored.toString()) : suDefaultBuildSteps();
}

void SuBuildStepsPagePrivate::writeSteps()
{
    QSettings store = owner->settings();
    store.setValue(stepsKey(), suBuildStepsToJson(steps));
}

QString SuBuildStepsPagePrivate::rowText(int tab, const SuBuildStep& step) const
{
    if (step.kind == SuBuildStepKind::System)
    {
        const QStringList preview = previewForTab(tab);
        return preview.isEmpty() ?
                   actionLabel(tab) :
                   SuBuildStepsPage::tr("%1: %2").arg(actionLabel(tab), preview.join(QStringLiteral(" && ")));
    }
    const QString label = step.name.isEmpty() ? SuBuildStepsPage::tr("Custom Process Step") : step.name;
    const QString summary = suBuildStepSummary(step);
    return summary.isEmpty() || summary == QStringLiteral("(no command)") ?
               label :
               QStringLiteral("%1: %2").arg(label, summary);
}

QString SuBuildStepsPagePrivate::systemNoteText(int tab) const
{
    const QStringList preview = previewForTab(tab);
    if (preview.isEmpty())
    {
        return SuBuildStepsPage::tr("No %1 command is available for this build system.")
            .arg(actionLabel(tab).toLower());
    }
    return SuBuildStepsPage::tr("Runs the build system's %1 command:\n%2")
        .arg(actionLabel(tab).toLower(), preview.join(QLatin1Char { '\n' }));
}

void SuBuildStepsPagePrivate::refreshList(int tab, int selectedRow)
{
    QListWidget* list = listForTab(tab);
    QList<SuBuildStep>* stepsForList = stepsForTab(tab);
    if (!list || !stepsForList)
    {
        return;
    }
    const QSignalBlocker blocker { list };
    list->clear();
    for (const SuBuildStep& step : std::as_const(*stepsForList))
    {
        auto* item = new QListWidgetItem { rowText(tab, step), list };
        item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsUserCheckable);
        item->setCheckState(step.enabled ? Qt::Checked : Qt::Unchecked);
        if (step.kind == SuBuildStepKind::System)
        {
            item->setToolTip(SuBuildStepsPage::tr("The build system's own %1 command; disable it to run only custom "
                                                  "steps.")
                                 .arg(actionLabel(tab).toLower()));
        }
    }
    if (!stepsForList->isEmpty())
    {
        const int row = selectedRow >= 0 ? selectedRow : qMax(0, list->currentRow());
        list->setCurrentRow(qBound(0, row, static_cast<int>(stepsForList->size()) - 1));
    }
    updateButtons();
}

void SuBuildStepsPagePrivate::refreshAllLists()
{
    for (int tab = 0; tab < 4; ++tab)
    {
        refreshList(tab, tab == currentTab() ? qMax(0, listForTab(tab)->currentRow()) : 0);
    }
}

void SuBuildStepsPagePrivate::updateRow(int tab, int row)
{
    QListWidget* list = listForTab(tab);
    QList<SuBuildStep>* stepsForList = stepsForTab(tab);
    if (!list || !stepsForList || row < 0 || row >= stepsForList->size() || !list->item(row))
    {
        return;
    }
    const QSignalBlocker blocker { list };
    list->item(row)->setText(rowText(tab, stepsForList->at(row)));
}

void SuBuildStepsPagePrivate::populateDetails()
{
    const int tab = currentTab();
    QList<SuBuildStep>* stepsForList = stepsForTab(tab);
    QListWidget* list = listForTab(tab);
    const int row = list ? list->currentRow() : -1;
    const bool valid = stepsForList && row >= 0 && row < stepsForList->size();
    const bool system = valid && stepsForList->at(row).kind == SuBuildStepKind::System;

    detailsForm->setVisible(!system);
    systemNote->setVisible(system);
    environmentError->clear();

    if (!valid)
    {
        updateButtons();
        return;
    }
    if (system)
    {
        systemNote->setText(systemNoteText(tab));
        updateButtons();
        return;
    }

    const SuBuildStep& step = stepsForList->at(row);
    const QSignalBlocker nameBlocker { nameEdit };
    const QSignalBlocker commandBlocker { commandEdit };
    const QSignalBlocker argumentsBlocker { argumentsEdit };
    const QSignalBlocker workingBlocker { workingDirectoryEdit };
    const QSignalBlocker environmentBlocker { environmentEdit };
    nameEdit->setText(step.name);
    commandEdit->setText(step.program);
    argumentsEdit->setText(formatArguments(step.arguments));
    workingDirectoryEdit->setText(step.workingDirectory);
    environmentEdit->setPlainText(environmentText(step.environment));
    updateButtons();
}

void SuBuildStepsPagePrivate::retranslateUi()
{
    configurationLabel->setText(SuBuildStepsPage::tr("Active build configuration:"));
    configuration->setToolTip(
        SuBuildStepsPage::tr("Steps are stored per configuration; the selected one becomes the project's active "
                             "configuration."));
    for (int tab = 0; tab < tabs->count(); ++tab)
    {
        tabs->setTabText(tab, actionLabel(tab));
    }
    for (int tab = 0; tab < lists.size(); ++tab)
    {
        QListWidget* list = lists.at(tab);
        list->setToolTip(SuBuildStepsPage::tr("Steps run in this order. The first entry is the build system's own "
                                              "command for this action."));
        QList<SuBuildStep>* stepsForList = stepsForTab(tab);
        if (!stepsForList)
        {
            continue;
        }
        const QSignalBlocker blocker { list };
        const int count = qMin(static_cast<int>(stepsForList->size()), list->count());
        for (int row = 0; row < count; ++row)
        {
            QListWidgetItem* item = list->item(row);
            if (!item)
            {
                continue;
            }
            const SuBuildStep& step = stepsForList->at(row);
            item->setText(rowText(tab, step));
            if (step.kind == SuBuildStepKind::System)
            {
                item->setToolTip(SuBuildStepsPage::tr("The build system's own %1 command; disable it to run only "
                                                      "custom steps.")
                                     .arg(actionLabel(tab).toLower()));
            }
        }
    }
    addButton->setText(SuBuildStepsPage::tr("Add Step"));
    addCustomAction->setText(SuBuildStepsPage::tr("Custom Process Step"));
    removeButton->setText(SuBuildStepsPage::tr("Remove"));
    upButton->setText(SuBuildStepsPage::tr("Move Up"));
    downButton->setText(SuBuildStepsPage::tr("Move Down"));
    detailsGroup->setTitle(SuBuildStepsPage::tr("Step Details"));
    if (currentTab() >= 0)
    {
        systemNote->setText(systemNoteText(currentTab()));
    }
    nameLabel->setText(SuBuildStepsPage::tr("Name:"));
    nameEdit->setPlaceholderText(SuBuildStepsPage::tr("Shown in the step list; empty uses the command"));
    commandLabel->setText(SuBuildStepsPage::tr("Command:"));
    commandEdit->setPlaceholderText(SuBuildStepsPage::tr("Executable to run"));
    browseCommandButton->setText(SuBuildStepsPage::tr("Browse..."));
    argumentsLabel->setText(SuBuildStepsPage::tr("Arguments:"));
    argumentsEdit->setPlaceholderText(SuBuildStepsPage::tr("Passed verbatim; quote arguments that contain spaces"));
    workingDirectoryLabel->setText(SuBuildStepsPage::tr("Working directory:"));
    workingDirectoryEdit->setPlaceholderText(SuBuildStepsPage::tr("Empty means the project directory"));
    browseWorkingButton->setText(SuBuildStepsPage::tr("Browse..."));
    environmentLabel->setText(SuBuildStepsPage::tr("Environment:"));
    environmentEdit->setPlaceholderText(
        SuBuildStepsPage::tr("One KEY=VALUE per line; empty uses the build environment"));
    if (!environmentError->text().isEmpty())
    {
        environmentError->setText(SuBuildStepsPage::tr("Environment lines must be KEY=VALUE."));
    }
}

void SuBuildStepsPagePrivate::updateButtons()
{
    const int tab = currentTab();
    QListWidget* list = listForTab(tab);
    QList<SuBuildStep>* stepsForList = stepsForTab(tab);
    const int row = list ? list->currentRow() : -1;
    const bool valid = stepsForList && row >= 0 && row < stepsForList->size();
    const bool system = valid && stepsForList->at(row).kind == SuBuildStepKind::System;
    removeButton->setEnabled(valid && !system);
    upButton->setEnabled(valid && row > 0);
    downButton->setEnabled(valid && row + 1 < stepsForList->size());
}

void SuBuildStepsPagePrivate::applyDetails()
{
    const int tab = currentTab();
    QListWidget* list = listForTab(tab);
    QList<SuBuildStep>* stepsForList = stepsForTab(tab);
    const int row = list ? list->currentRow() : -1;
    if (!stepsForList || row < 0 || row >= stepsForList->size() ||
        stepsForList->at(row).kind == SuBuildStepKind::System)
    {
        return;
    }

    QMap<QString, QString> environment;
    if (!parseEnvironmentText(environmentEdit->toPlainText(), &environment))
    {
        environmentError->setText(SuBuildStepsPage::tr("Environment lines must be KEY=VALUE."));
        return;
    }
    environmentError->clear();

    SuBuildStep& step = (*stepsForList)[row];
    step.name = nameEdit->text().trimmed();
    step.program = commandEdit->text().trimmed();
    step.arguments = QProcess::splitCommand(argumentsEdit->text());
    step.workingDirectory = workingDirectoryEdit->text().trimmed();
    step.environment = environment;
    writeSteps();
    updateRow(tab, row);
}

void SuBuildStepsPagePrivate::configurationChanged()
{
    if (loading)
    {
        return;
    }
    const QString id = configuration->currentData().toString();
    if (id.isEmpty() || id == configurationId)
    {
        return;
    }
    configurationId = id;
    QSettings store = owner->settings();
    store.setValue(QStringLiteral("build/activeConfiguration"), configurationId);
    if (auto* buildService = service(); buildService && !projectName.isEmpty())
    {
        buildService->refreshArtifacts(projectName);
    }
    loadConfiguration();
}

void SuBuildStepsPagePrivate::enabledToggled(QListWidgetItem* item)
{
    if (loading || !item)
    {
        return;
    }
    for (int tab = 0; tab < lists.size(); ++tab)
    {
        QListWidget* list = lists.at(tab);
        if (list->row(item) < 0)
        {
            continue;
        }
        QList<SuBuildStep>* stepsForList = stepsForTab(tab);
        const int row = list->row(item);
        if (stepsForList && row >= 0 && row < stepsForList->size())
        {
            (*stepsForList)[row].enabled = item->checkState() == Qt::Checked;
            writeSteps();
        }
        return;
    }
}

void SuBuildStepsPagePrivate::addCustomStep()
{
    const int tab = currentTab();
    QList<SuBuildStep>* stepsForList = stepsForTab(tab);
    QListWidget* list = listForTab(tab);
    if (!stepsForList || !list)
    {
        return;
    }
    SuBuildStep step;
    step.kind = SuBuildStepKind::Command;
    stepsForList->append(step);
    writeSteps();
    refreshList(tab, static_cast<int>(stepsForList->size()) - 1);
    populateDetails();
    commandEdit->setFocus();
}

void SuBuildStepsPagePrivate::removeSelected()
{
    const int tab = currentTab();
    QList<SuBuildStep>* stepsForList = stepsForTab(tab);
    QListWidget* list = listForTab(tab);
    const int row = list ? list->currentRow() : -1;
    if (!stepsForList || row < 0 || row >= stepsForList->size() ||
        stepsForList->at(row).kind == SuBuildStepKind::System)
    {
        return;
    }
    stepsForList->removeAt(row);
    writeSteps();
    refreshList(tab, qMin(row, static_cast<int>(stepsForList->size()) - 1));
    populateDetails();
}

void SuBuildStepsPagePrivate::moveSelected(int delta)
{
    const int tab = currentTab();
    QList<SuBuildStep>* stepsForList = stepsForTab(tab);
    QListWidget* list = listForTab(tab);
    const int row = list ? list->currentRow() : -1;
    const int target = row + delta;
    if (!stepsForList || row < 0 || target < 0 || target >= stepsForList->size())
    {
        return;
    }
    stepsForList->swapItemsAt(row, target);
    writeSteps();
    refreshList(tab, target);
    populateDetails();
}

// -----------------------------------------------------------------------------

SuBuildStepsPage::SuBuildStepsPage(const QString& group, SuProject* project, QWidget* parent) :
    SuPreferencesPage { parent }, impl { new SuBuildStepsPagePrivate { this, group } }
{
    if (project)
    {
        impl->projectName = project->name();
        impl->projectDirectory = project->location();
    }
    impl->buildUi();
    if (!project)
    {
        setEnabled(false);
    }
}

SuBuildStepsPage::~SuBuildStepsPage()
{
    delete impl;
}

QString SuBuildStepsPage::settingsGroup() const
{
    return impl->group;
}

QString SuBuildStepsPage::name() const
{
    return tr("Steps");
}

bool SuBuildStepsPage::matchesFilter(const QString& filterText) const
{
    const QString term = filterText.trimmed();
    if (term.isEmpty())
    {
        return true;
    }
    QStringList terms { impl->group, name() };
    for (int tab = 0; tab < 4; ++tab)
    {
        terms.append(impl->actionLabel(tab));
        QList<SuBuildStep>* stepsForList = impl->stepsForTab(tab);
        if (!stepsForList)
        {
            continue;
        }
        for (const SuBuildStep& step : std::as_const(*stepsForList))
        {
            terms.append(step.name);
            terms.append(step.program);
            terms.append(step.arguments.join(QLatin1Char { ' ' }));
        }
        terms.append(impl->previewForTab(tab).join(QLatin1Char { ' ' }));
    }
    return terms.join(QLatin1Char { ' ' }).contains(term, Qt::CaseInsensitive);
}

void SuBuildStepsPage::restoreDefaults()
{
    impl->steps = suDefaultBuildSteps();
    impl->writeSteps();
    impl->refreshAllLists();
    impl->populateDetails();
}

void SuBuildStepsPage::retranslateUi()
{
    impl->retranslateUi();
}

void SuBuildStepsPage::loadSettings()
{
    impl->loading = true;
    impl->configurationId = impl->activeConfigurationId();
    impl->refreshConfigurations();
    if (impl->configuration->count() > 0 && !impl->configuration->currentData().toString().isEmpty())
    {
        impl->configurationId = impl->configuration->currentData().toString();
    }
    impl->loadConfiguration();
    impl->loading = false;
}

QT_END_NAMESPACE
