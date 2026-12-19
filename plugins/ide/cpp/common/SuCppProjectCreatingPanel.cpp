// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuCppProjectCreatingPanel.h"

#include <QComboBox>
#include <QCoreApplication>
#include <QDir>
#include <QFrame>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QRadioButton>
#include <QScrollArea>
#include <QSizePolicy>
#include <QSpacerItem>
#include <QVBoxLayout>

QT_BEGIN_NAMESPACE

class SuCppProjectCreatingPanelPrivate
{
public:
    explicit SuCppProjectCreatingPanelPrivate(SuCppProjectCreatingPanel* interface);
    void setupUi();
    void retranslateUi();
    void updateExtraDataEnabled(bool ready);

public:
    SuCppProjectCreatingPanel* owner;
    QWidget* extraDataWidget { nullptr };
    QVBoxLayout* extraDataLayout { nullptr };
    QGroupBox* projectGroupBox { nullptr };
    QRadioButton* cppRadioButton { nullptr };
    QComboBox* cppStdComboBox { nullptr };
    QRadioButton* cRadioButton { nullptr };
    QComboBox* cStdComboBox { nullptr };
    QGroupBox* targetGroupBox { nullptr };
    QComboBox* targetTypeComboBox { nullptr };
    QLabel* cppStdLabel { nullptr };
    QLabel* cStdLabel { nullptr };
    QLabel* targetLabel { nullptr };
};

// -----------------------------------------------------------------------------

SuCppProjectCreatingPanel::SuCppProjectCreatingPanel(SuProjectCreator* creator, QWidget* parent) :
    SuProjectCreatingPanel { creator, parent }, impl { new SuCppProjectCreatingPanelPrivate { this } }
{
    impl->setupUi();

    QObject::connect(this, &SuProjectCreatingPanel::readyToCreate, this, [this](bool ready)
    {
        impl->updateExtraDataEnabled(ready);
    });
    impl->updateExtraDataEnabled(canCreate());
}

SuCppProjectCreatingPanel::~SuCppProjectCreatingPanel()
{
    delete impl;
}

bool SuCppProjectCreatingPanel::isCppProject() const
{
    return impl->cppRadioButton->isChecked();
}

QString SuCppProjectCreatingPanel::languageStandard() const
{
    return isCppProject() ? impl->cppStdComboBox->currentText() : impl->cStdComboBox->currentText();
}

SuCppTargetType SuCppProjectCreatingPanel::targetType() const
{
    bool ok;
    auto type = impl->targetTypeComboBox->currentData().toInt(&ok);
    return ok ? static_cast<SuCppTargetType>(type) : SuCppTargetType::Executable;
}

QWidget* SuCppProjectCreatingPanel::extraDataWidget() const
{
    return impl->extraDataWidget;
}

QVBoxLayout* SuCppProjectCreatingPanel::extraDataLayout() const
{
    return impl->extraDataLayout;
}

int SuCppProjectCreatingPanel::indexOfBottomSpacer() const
{
    return impl->extraDataLayout->count() - 1;
}

// -----------------------------------------------------------------------------

SuCppProjectCreatingPanelPrivate::SuCppProjectCreatingPanelPrivate(SuCppProjectCreatingPanel* interface) :
    owner { interface }
{
}

void SuCppProjectCreatingPanelPrivate::setupUi()
{
    extraDataWidget = new QWidget();
    extraDataWidget->setObjectName("extraDataWidget");
    extraDataLayout = new QVBoxLayout(extraDataWidget);
    extraDataLayout->setSpacing(9);

    projectGroupBox = new QGroupBox(extraDataWidget);
    auto gridLayout = new QGridLayout(projectGroupBox);
    gridLayout->setHorizontalSpacing(40);
    cppRadioButton = new QRadioButton(projectGroupBox);
    cppRadioButton->setObjectName("cppRadioButton");

    gridLayout->addWidget(cppRadioButton, 0, 0, 1, 1);

    auto cppStdFrame = new QFrame(projectGroupBox);
    cppStdFrame->setFrameShape(QFrame::Shape::NoFrame);
    cppStdFrame->setFrameShadow(QFrame::Shadow::Raised);
    auto hLayout1 = new QHBoxLayout(cppStdFrame);
    hLayout1->setContentsMargins(0, 0, 0, 0);
    cppStdLabel = new QLabel(cppStdFrame);

    hLayout1->addWidget(cppStdLabel);

    cppStdComboBox = new QComboBox(cppStdFrame);
    cppStdComboBox->setObjectName("cppStdComboBox");
    cppStdComboBox->addItem(QString("98"));
    cppStdComboBox->addItem(QString("03"));
    cppStdComboBox->addItem(QString("11"));
    cppStdComboBox->addItem(QString("14"));
    cppStdComboBox->addItem(QString("17"));
    cppStdComboBox->addItem(QString("20"));
    cppStdComboBox->addItem(QString("23"));
    cppStdComboBox->addItem(QString("26"));
    QSizePolicy sizePolicy(QSizePolicy::Policy::Minimum, QSizePolicy::Policy::Fixed);
    sizePolicy.setHorizontalStretch(0);
    sizePolicy.setVerticalStretch(0);
    sizePolicy.setHeightForWidth(cppStdComboBox->sizePolicy().hasHeightForWidth());
    cppStdComboBox->setSizePolicy(sizePolicy);
    cppStdComboBox->setMinimumSize(QSize(60, 0));
    cppStdComboBox->setCurrentText(QString("23"));

    hLayout1->addWidget(cppStdComboBox);

    auto hSpacer1 = new QSpacerItem(40, 20, QSizePolicy::Policy::Expanding, QSizePolicy::Policy::Minimum);

    hLayout1->addItem(hSpacer1);

    gridLayout->addWidget(cppStdFrame, 0, 1, 1, 1);

    cRadioButton = new QRadioButton(projectGroupBox);
    cRadioButton->setObjectName("cRadioButton");

    gridLayout->addWidget(cRadioButton, 1, 0, 1, 1);

    auto cStdFrame = new QFrame(projectGroupBox);
    cStdFrame->setFrameShape(QFrame::Shape::NoFrame);
    cStdFrame->setFrameShadow(QFrame::Shadow::Raised);
    auto hLayout2 = new QHBoxLayout(cStdFrame);
    hLayout2->setContentsMargins(0, 0, 0, 0);
    cStdLabel = new QLabel(cStdFrame);

    hLayout2->addWidget(cStdLabel);

    cStdComboBox = new QComboBox(cStdFrame);
    cStdComboBox->setObjectName("cStdComboBox");
    cStdComboBox->addItem(QString("90"));
    cStdComboBox->addItem(QString("99"));
    cStdComboBox->addItem(QString("11"));
    cStdComboBox->addItem(QString("20"));
    cStdComboBox->addItem(QString("23"));
    sizePolicy.setHeightForWidth(cStdComboBox->sizePolicy().hasHeightForWidth());
    cStdComboBox->setSizePolicy(sizePolicy);
    cStdComboBox->setMinimumSize(QSize(60, 0));
    cStdComboBox->setCurrentText(QString("11"));

    hLayout2->addWidget(cStdComboBox);

    auto hSpacer2 = new QSpacerItem(40, 20, QSizePolicy::Policy::Expanding, QSizePolicy::Policy::Minimum);

    hLayout2->addItem(hSpacer2);

    gridLayout->addWidget(cStdFrame, 1, 1, 1, 1);

    extraDataLayout->addWidget(projectGroupBox);

    targetGroupBox = new QGroupBox(extraDataWidget);
    auto hLayout3 = new QHBoxLayout(targetGroupBox);
    targetLabel = new QLabel(targetGroupBox);

    hLayout3->addWidget(targetLabel);

    targetTypeComboBox = new QComboBox(targetGroupBox);
    targetTypeComboBox->setObjectName("targetTypeComboBox");
    targetTypeComboBox->addItem(QString(), static_cast<int>(SuCppTargetType::Executable));
    targetTypeComboBox->addItem(QString(), static_cast<int>(SuCppTargetType::SharedLibrary));
    targetTypeComboBox->addItem(QString(), static_cast<int>(SuCppTargetType::StaticLibrary));
    sizePolicy.setHeightForWidth(targetTypeComboBox->sizePolicy().hasHeightForWidth());
    targetTypeComboBox->setSizePolicy(sizePolicy);
    targetTypeComboBox->setMinimumSize(QSize(200, 0));
    targetTypeComboBox->setCurrentIndex(0);

    hLayout3->addWidget(targetTypeComboBox);

    auto hSpacer3 = new QSpacerItem(40, 20, QSizePolicy::Policy::Expanding, QSizePolicy::Policy::Minimum);

    hLayout3->addItem(hSpacer3);

    extraDataLayout->addWidget(targetGroupBox);

    auto vSpacer = new QSpacerItem(20, 40, QSizePolicy::Policy::Minimum, QSizePolicy::Policy::Expanding);

    extraDataLayout->addItem(vSpacer);

    owner->customArea()->setWidget(extraDataWidget);

    cppRadioButton->setChecked(true);
    cppStdFrame->setEnabled(true);
    cStdFrame->setEnabled(false);

    QObject::connect(cppRadioButton, &QRadioButton::toggled, owner, [cppStdFrame, cStdFrame](bool checked)
    {
        cppStdFrame->setEnabled(checked);
        cStdFrame->setEnabled(!checked);
    });

    retranslateUi();
}

void SuCppProjectCreatingPanelPrivate::retranslateUi()
{
    projectGroupBox->setTitle(QCoreApplication::translate("SuCppProjectCreatingPanel", "Project Type", nullptr));
    cppRadioButton->setText(QCoreApplication::translate("SuCppProjectCreatingPanel", "C++ project", nullptr));
    cppStdLabel->setText(QCoreApplication::translate("SuCppProjectCreatingPanel", "Language Standard:", nullptr));

    cRadioButton->setText(QCoreApplication::translate("SuCppProjectCreatingPanel", "C project", nullptr));
    cStdLabel->setText(QCoreApplication::translate("SuCppProjectCreatingPanel", "Language Standard:", nullptr));

    targetGroupBox->setTitle(QCoreApplication::translate("SuCppProjectCreatingPanel", "Build Target Type", nullptr));
    targetLabel->setText(QCoreApplication::translate("SuCppProjectCreatingPanel", "Target type:", nullptr));
    targetTypeComboBox->setItemText(0, QCoreApplication::translate("SuCppProjectCreatingPanel", "Executable", nullptr));
    targetTypeComboBox->setItemText(
        1, QCoreApplication::translate("SuCppProjectCreatingPanel", "Shared Library", nullptr));
    targetTypeComboBox->setItemText(
        2, QCoreApplication::translate("SuCppProjectCreatingPanel", "Static Library", nullptr));
}

void SuCppProjectCreatingPanelPrivate::updateExtraDataEnabled(bool ready)
{
    if (!extraDataWidget)
    {
        return;
    }

    const QString directory = owner->projectDirectory();
    bool nonEmptyDirectory = false;
    if (!directory.isEmpty())
    {
        const QDir dir { directory };
        if (dir.exists())
        {
            nonEmptyDirectory = !dir.entryList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden).isEmpty();
        }
    }

    extraDataWidget->setEnabled(ready && !nonEmptyDirectory);
}

QT_END_NAMESPACE
