// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuOutlineFilterDialog.h"

#include "SuItemViewDefaults.h"

#include <QDialogButtonBox>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QVBoxLayout>

QT_BEGIN_NAMESPACE

namespace
{
constexpr int SettingKeyRole = Qt::UserRole;
}

SuOutlineFilterDialog::SuOutlineFilterDialog(const QList<SuOutlineFilterItem>& items,
                                             const QList<bool>& enabled,
                                             QWidget* parent) :
    QDialog { parent }
{
    setWindowTitle(tr("Outline Filters"));

    auto* mainLayout = new QVBoxLayout { this };
    mainLayout->setContentsMargins(0, 0, 0, 0);
    mainLayout->setSpacing(0);

    auto* headerLayout = new QVBoxLayout;
    headerLayout->setContentsMargins(9, 9, 9, 9);
    headerLayout->setSpacing(6);

    auto* headerLabel = new QLabel { this };
    QFont headerFont = headerLabel->font();
    headerFont.setBold(true);
    headerLabel->setFont(headerFont);
    headerLabel->setText(tr("Show or hide Outline groups"));
    headerLayout->addWidget(headerLabel);

    auto* descriptionLabel = new QLabel { tr("Unchecked kinds disappear from every Outline of this language."), this };
    descriptionLabel->setWordWrap(true);
    headerLayout->addWidget(descriptionLabel);

    mainLayout->addLayout(headerLayout);

    auto* line = new QFrame { this };
    line->setFrameShape(QFrame::HLine);
    line->setFrameShadow(QFrame::Sunken);
    mainLayout->addWidget(line);

    auto* contentLayout = new QHBoxLayout;
    contentLayout->setContentsMargins(9, 9, 9, 9);
    contentLayout->setSpacing(9);

    mList = new QListWidget { this };
    mList->setObjectName(QStringLiteral("outlineFilterList"));
    mList->setAlternatingRowColors(true);
    mList->setEditTriggers(QAbstractItemView::NoEditTriggers);
    mList->setSelectionMode(QAbstractItemView::NoSelection);
    SuItemViewDefaults::apply(mList, this);

    for (int index = 0; index < items.size(); ++index)
    {
        const SuOutlineFilterItem& item = items.at(index);
        auto* row = new QListWidgetItem { mList };
        row->setText(item.name);
        if (!item.icon.isNull())
        {
            row->setIcon(item.icon);
        }
        row->setData(SettingKeyRole, QString { item.settingKey });
        row->setFlags(row->flags() | Qt::ItemIsUserCheckable);
        const bool isEnabled = index < enabled.size() ? enabled.at(index) : true;
        row->setCheckState(isEnabled ? Qt::Checked : Qt::Unchecked);
    }

    contentLayout->addWidget(mList, 1);

    auto* buttonLayout = new QVBoxLayout;
    buttonLayout->setSpacing(6);

    auto* checkAllButton = new QPushButton { tr("&Check All"), this };
    buttonLayout->addWidget(checkAllButton);

    auto* uncheckAllButton = new QPushButton { tr("&Uncheck All"), this };
    buttonLayout->addWidget(uncheckAllButton);

    buttonLayout->addStretch(1);
    contentLayout->addLayout(buttonLayout);

    mainLayout->addLayout(contentLayout);

    auto* buttonBox = new QDialogButtonBox { QDialogButtonBox::Close, this };
    buttonBox->setContentsMargins(9, 9, 9, 9);
    mainLayout->addWidget(buttonBox);

    // Connect after the rows are filled, so building the list applies no filter change.
    connect(mList, &QListWidget::itemChanged, this, [this](QListWidgetItem* item)
    {
        if (!item)
        {
            return;
        }

        emit filterToggled(item->data(SettingKeyRole).toString(), item->checkState() == Qt::Checked);
    });
    connect(checkAllButton, &QPushButton::clicked, this, [this]()
    {
        setAllChecked(true);
    });
    connect(uncheckAllButton, &QPushButton::clicked, this, [this]()
    {
        setAllChecked(false);
    });
    connect(buttonBox, &QDialogButtonBox::rejected, this, &QDialog::close);

    resize(360, 360);
}

void SuOutlineFilterDialog::setAllChecked(bool checked)
{
    if (!mList)
    {
        return;
    }

    const Qt::CheckState state = checked ? Qt::Checked : Qt::Unchecked;
    for (int row = 0; row < mList->count(); ++row)
    {
        QListWidgetItem* item = mList->item(row);
        if (item && item->checkState() != state)
        {
            item->setCheckState(state);
        }
    }
}

QT_END_NAMESPACE
