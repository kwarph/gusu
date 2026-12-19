// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuProjectCreatingPanel.h"
#include "SuProject.h"
#include "SuProjectCreator.h"

#include <QcwOverlayScrollArea.h>

#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFrame>
#include <QGridLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QVBoxLayout>

QT_BEGIN_NAMESPACE

class SuProjectCreatingPanelPrivate
{
public:
    explicit SuProjectCreatingPanelPrivate(SuProjectCreatingPanel* interface);

    void setupUi();
    void chooseDirectory();
    void fillNameFromDirectory(const QString& path);

public:
    SuProjectCreatingPanel* owner;
    SuProjectCreator* creator { nullptr };
    QLineEdit* nameEdit { nullptr };
    QLineEdit* dirEdit { nullptr };
    QLabel* errorLabel { nullptr };
    QcwOverlayScrollArea* customArea { nullptr };
};

// -----------------------------------------------------------------------------

SuProjectCreatingPanel::SuProjectCreatingPanel(SuProjectCreator* creator, QWidget* parent) :
    QWidget { parent }, impl { new SuProjectCreatingPanelPrivate { this } }
{
    impl->creator = creator;
    impl->setupUi();

    QObject::connect(impl->nameEdit, &QLineEdit::textChanged, this, [this]
    {
        updateReadyState();
    });

    QObject::connect(impl->dirEdit, &QLineEdit::textChanged, this, [this]
    {
        updateReadyState();
    });

    // A path typed by hand is complete when editing finishes; only then derive a name.
    QObject::connect(impl->dirEdit, &QLineEdit::editingFinished, this, [this]
    {
        impl->fillNameFromDirectory(impl->dirEdit->text());
        updateReadyState();
    });

    updateReadyState();
}

SuProjectCreatingPanel::~SuProjectCreatingPanel()
{
    delete impl;
}

QPair<SuProject*, QString> SuProjectCreatingPanel::create()
{
    if (!impl->creator)
    {
        const QString error = tr("No project creator is available.");
        impl->errorLabel->setText(error);
        return { nullptr, error };
    }

    impl->creator->setExtraDataForCreating(extraData());

    QString error;
    auto* project = impl->creator->createOrAdd(projectName(), projectDirectory(), &error);
    impl->errorLabel->setText(project ? QString {} : error);
    return { project, error };
}

bool SuProjectCreatingPanel::canCreate() const
{
    return validate().first;
}

void SuProjectCreatingPanel::discardProject(SuProject* project)
{
    if (!project)
    {
        return;
    }

    if (impl->creator)
    {
        impl->creator->discardProject(project);
        return;
    }

    delete project;
}

QPair<bool, QString> SuProjectCreatingPanel::validate() const
{
    if (!impl->creator)
    {
        return { false, tr("No project creator is available.") };
    }

    QString error;
    const bool accepted = impl->creator->validateTarget(projectName(), projectDirectory(), &error);
    return { accepted, accepted ? QString {} : error };
}

void SuProjectCreatingPanel::updateReadyState()
{
    const auto result = validate();
    impl->errorLabel->setText(result.first ? QString {} : result.second);
    emit readyToCreate(result.first);
}

QScrollArea* SuProjectCreatingPanel::customArea()
{
    return impl->customArea;
}

QString SuProjectCreatingPanel::projectName() const
{
    return impl->nameEdit->text().trimmed();
}

QString SuProjectCreatingPanel::projectDirectory() const
{
    return impl->dirEdit->text().trimmed();
}

// -----------------------------------------------------------------------------

SuProjectCreatingPanelPrivate::SuProjectCreatingPanelPrivate(SuProjectCreatingPanel* interface) :
    owner { interface }
{
}

void SuProjectCreatingPanelPrivate::setupUi()
{
    auto mainLayout = new QVBoxLayout(owner);
    mainLayout->setContentsMargins(9, 9, 9, 9);
    mainLayout->setSpacing(9);

    auto descriptionLabel = new QLabel(
        SuProjectCreatingPanel::tr("Create a new project, or add an existing project to this workspace."), owner);
    descriptionLabel->setObjectName("descriptionLabel");
    descriptionLabel->setWordWrap(true);
    mainLayout->addWidget(descriptionLabel);

    auto gridLayout = new QGridLayout();
    gridLayout->setSpacing(9);

    auto nameLabel = new QLabel(SuProjectCreatingPanel::tr("Project name:"), owner);
    gridLayout->addWidget(nameLabel, 0, 0, 1, 1);

    nameEdit = new QLineEdit(owner);
    nameEdit->setObjectName("nameEdit");
    gridLayout->addWidget(nameEdit, 0, 1, 1, 1);

    auto directoryLabel = new QLabel(SuProjectCreatingPanel::tr("Project directory:"), owner);
    gridLayout->addWidget(directoryLabel, 1, 0, 1, 1);

    dirEdit = new QLineEdit(owner);
    dirEdit->setObjectName("dirEdit");
    dirEdit->setPlaceholderText(SuProjectCreatingPanel::tr("Select an existing directory or type a new path"));
    gridLayout->addWidget(dirEdit, 1, 1, 1, 1);

    auto openButton = new QPushButton(SuProjectCreatingPanel::tr("&Browse..."), owner);
    gridLayout->addWidget(openButton, 1, 2, 1, 1);

    mainLayout->addLayout(gridLayout);

    errorLabel = new QLabel(owner);
    errorLabel->setObjectName("errorLabel");
    errorLabel->setWordWrap(true);
    errorLabel->setStyleSheet(QStringLiteral("#errorLabel { color: #b00020; }"));
    errorLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    mainLayout->addWidget(errorLabel);

    customArea = new QcwOverlayScrollArea(owner);
    customArea->setObjectName("customArea");
    customArea->setSizePolicy(QSizePolicy::Policy::Expanding, QSizePolicy::Policy::Expanding);
    customArea->setWidgetResizable(true);
    customArea->setFrameShape(QFrame::NoFrame);
    mainLayout->addWidget(customArea, 1);

    QObject::connect(openButton, &QPushButton::clicked, owner, [this]
    {
        chooseDirectory();
    });
}

void SuProjectCreatingPanelPrivate::chooseDirectory()
{
    const QString path = QFileDialog::getExistingDirectory(
        owner, SuProjectCreatingPanel::tr("Choose Project Directory"), QDir::homePath());
    if (path.isEmpty())
    {
        return;
    }

    dirEdit->setText(path);
    fillNameFromDirectory(path);
}

void SuProjectCreatingPanelPrivate::fillNameFromDirectory(const QString& path)
{
    if (!nameEdit->text().trimmed().isEmpty())
    {
        return;
    }

    QString name = QFileInfo { path }.fileName();
    if (name.isEmpty())
    {
        name = QDir { path }.dirName();
    }
    if (!name.isEmpty())
    {
        nameEdit->setText(name);
    }
}

QT_END_NAMESPACE
