// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuProjectFilterDialog.h"

#include "SuItemViewDefaults.h"
#include "SuProjectFilters.h"

#include <QAbstractButton>
#include <QCheckBox>
#include <QDialogButtonBox>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QListWidgetItem>
#include <QPushButton>
#include <QVBoxLayout>

QT_BEGIN_NAMESPACE

SuProjectFilterDialog::SuProjectFilterDialog(const QHash<QString, bool>& enabled,
                                             const QStringList& customPatterns,
                                             QWidget* parent) :
    QDialog { parent }
{
    setWindowTitle(tr("Project Filters"));
    setObjectName(QStringLiteral("projectFilterDialog"));

    auto* mainLayout = new QVBoxLayout { this };
    mainLayout->setContentsMargins(0, 0, 0, 0);
    mainLayout->setSpacing(0);

    auto* headerLayout = new QVBoxLayout;
    headerLayout->setContentsMargins(9, 9, 9, 9);
    headerLayout->setSpacing(6);

    auto* headerLabel = new QLabel { tr("Hide from the Project view"), this };
    QFont headerFont = headerLabel->font();
    headerFont.setBold(true);
    headerLabel->setFont(headerFont);
    headerLayout->addWidget(headerLabel);

    auto* descriptionLabel =
        new QLabel { tr("Checked items disappear from every Project view. Changes apply when you press OK."), this };
    descriptionLabel->setWordWrap(true);
    headerLayout->addWidget(descriptionLabel);

    mainLayout->addLayout(headerLayout);

    auto* line = new QFrame { this };
    line->setFrameShape(QFrame::HLine);
    line->setFrameShadow(QFrame::Sunken);
    mainLayout->addWidget(line);

    auto* contentLayout = new QVBoxLayout;
    contentLayout->setContentsMargins(9, 9, 9, 9);
    contentLayout->setSpacing(6);

    for (const SuProjectFilterItem& item : SuProjectFilterState::items())
    {
        const QString id = item.id;
        auto* check = new QCheckBox { item.name, this };
        check->setObjectName(QStringLiteral("projectFilter_") + id);
        check->setChecked(enabled.value(id, item.defaultEnabled));
        check->setToolTip(item.description);
        contentLayout->addWidget(check);
        mChecks.insert(id, check);
    }

    auto* customLine = new QFrame { this };
    customLine->setFrameShape(QFrame::HLine);
    customLine->setFrameShadow(QFrame::Sunken);
    contentLayout->addWidget(customLine);

    auto* customLabel = new QLabel { tr("Custom patterns"), this };
    QFont customFont = customLabel->font();
    customFont.setBold(true);
    customLabel->setFont(customFont);
    contentLayout->addWidget(customLabel);

    auto* customHint =
        new QLabel { tr("One name glob per line: * matches any text, ? one character, and a trailing / "
                        "limits a pattern to folders. Matching is case-insensitive and names only, not paths."),
                     this };
    customHint->setWordWrap(true);
    contentLayout->addWidget(customHint);

    mPatternList = new QListWidget { this };
    mPatternList->setObjectName(QStringLiteral("projectFilterPatterns"));
    mPatternList->setAlternatingRowColors(true);
    mPatternList->setSelectionMode(QAbstractItemView::ExtendedSelection);
    mPatternList->setEditTriggers(QAbstractItemView::DoubleClicked | QAbstractItemView::EditKeyPressed);
    mPatternList->setMinimumHeight(110);
    SuItemViewDefaults::apply(mPatternList, this);
    contentLayout->addWidget(mPatternList, 1);

    for (const QString& pattern : customPatterns)
    {
        appendPattern(pattern);
    }

    auto* inputLayout = new QHBoxLayout;
    inputLayout->setSpacing(6);

    mPatternEdit = new QLineEdit { this };
    mPatternEdit->setObjectName(QStringLiteral("projectFilterPatternEdit"));
    mPatternEdit->setPlaceholderText(tr("Example: *.log or build/"));
    mPatternEdit->setClearButtonEnabled(true);
    inputLayout->addWidget(mPatternEdit, 1);

    auto* addButton = new QPushButton { tr("Add"), this };
    addButton->setObjectName(QStringLiteral("projectFilterAddButton"));
    inputLayout->addWidget(addButton);

    mRemoveButton = new QPushButton { tr("Remove"), this };
    mRemoveButton->setObjectName(QStringLiteral("projectFilterRemoveButton"));
    inputLayout->addWidget(mRemoveButton);

    contentLayout->addLayout(inputLayout);
    mainLayout->addLayout(contentLayout, 1);

    auto* buttonBox =
        new QDialogButtonBox { QDialogButtonBox::Ok | QDialogButtonBox::Cancel | QDialogButtonBox::RestoreDefaults,
                               this };
    buttonBox->setContentsMargins(9, 9, 9, 9);
    mainLayout->addWidget(buttonBox);

    QObject::connect(addButton, &QPushButton::clicked, this, &SuProjectFilterDialog::addPattern);
    QObject::connect(mPatternEdit, &QLineEdit::returnPressed, this, &SuProjectFilterDialog::addPattern);
    QObject::connect(mRemoveButton, &QPushButton::clicked, this, &SuProjectFilterDialog::removeSelectedPatterns);
    QObject::connect(mPatternList, &QListWidget::itemSelectionChanged, this, &SuProjectFilterDialog::updateRemoveState);
    QObject::connect(buttonBox, &QDialogButtonBox::accepted, this, &QDialog::accept);
    QObject::connect(buttonBox, &QDialogButtonBox::rejected, this, &QDialog::reject);
    if (QPushButton* restoreButton = buttonBox->button(QDialogButtonBox::RestoreDefaults))
    {
        QObject::connect(restoreButton, &QPushButton::clicked, this, &SuProjectFilterDialog::restoreDefaults);
    }

    updateRemoveState();
    resize(480, 600);
}

QHash<QString, bool> SuProjectFilterDialog::enabledItems() const
{
    QHash<QString, bool> enabled;
    for (auto it = mChecks.cbegin(); it != mChecks.cend(); ++it)
    {
        enabled.insert(it.key(), it.value()->isChecked());
    }
    return enabled;
}

QStringList SuProjectFilterDialog::customPatterns() const
{
    QStringList patterns;
    for (int row = 0; row < mPatternList->count(); ++row)
    {
        const QString pattern = mPatternList->item(row)->text().trimmed();
        if (!pattern.isEmpty())
        {
            patterns.append(pattern);
        }
    }
    return patterns;
}

void SuProjectFilterDialog::addPattern()
{
    const QString pattern = mPatternEdit->text().trimmed();
    if (pattern.isEmpty())
    {
        return;
    }

    for (int row = 0; row < mPatternList->count(); ++row)
    {
        QListWidgetItem* item = mPatternList->item(row);
        if (item->text().compare(pattern, Qt::CaseInsensitive) == 0)
        {
            mPatternList->setCurrentItem(item);
            mPatternEdit->clear();
            return;
        }
    }

    appendPattern(pattern);
    mPatternEdit->clear();
    mPatternEdit->setFocus();
}

void SuProjectFilterDialog::removeSelectedPatterns()
{
    const QList<QListWidgetItem*> selected = mPatternList->selectedItems();
    for (QListWidgetItem* item : selected)
    {
        delete item;
    }
    updateRemoveState();
}

void SuProjectFilterDialog::restoreDefaults()
{
    for (const SuProjectFilterItem& item : SuProjectFilterState::items())
    {
        if (QCheckBox* check = mChecks.value(item.id))
        {
            check->setChecked(item.defaultEnabled);
        }
    }

    mPatternList->clear();
    updateRemoveState();
}

void SuProjectFilterDialog::appendPattern(const QString& pattern)
{
    const QString trimmed = pattern.trimmed();
    if (trimmed.isEmpty())
    {
        return;
    }

    auto* item = new QListWidgetItem { trimmed, mPatternList };
    item->setFlags(item->flags() | Qt::ItemIsEditable);
}

void SuProjectFilterDialog::updateRemoveState()
{
    if (mRemoveButton)
    {
        mRemoveButton->setEnabled(!mPatternList->selectedItems().isEmpty());
    }
}

QT_END_NAMESPACE
