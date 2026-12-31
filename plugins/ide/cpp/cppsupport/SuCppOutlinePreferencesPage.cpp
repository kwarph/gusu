// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuCppOutlinePreferencesPage.h"

#include "SuCppOutlineFilters.h"

#include <QCheckBox>
#include <QFormLayout>
#include <QLabel>
#include <QSignalBlocker>
#include <QVBoxLayout>
#include <QcwTopicService.h>

QT_BEGIN_NAMESPACE

SuCppOutlinePreferencesPage::SuCppOutlinePreferencesPage(QWidget* parent) :
    SuPreferencesPage { parent }, mItems { SuCppOutlineFilters::items() }
{
    auto* form = new QFormLayout;
    for (int index = 0; index < mItems.size(); ++index)
    {
        const SuOutlineFilterItem& item = mItems.at(index);
        auto* check = new QCheckBox { item.name, this };
        check->setObjectName(QStringLiteral("outlineFilter_%1").arg(QString { item.settingKey }.section('/', -1)));
        if (!item.icon.isNull())
        {
            check->setIcon(item.icon);
        }
        form->addRow(check);
        mChecks.append(check);
        connect(check, &QCheckBox::toggled, this, [this, index](bool enabled)
        {
            if (index >= 0 && index < mItems.size())
            {
                writeFilter(mItems.at(index), enabled);
            }
        });
    }

    mNote = new QLabel { tr("Unchecked kinds disappear from every C/C++ Outline. The same values are "
                            "available from the Outline view's filter dialog."),
                         this };
    mNote->setWordWrap(true);

    auto* layout = new QVBoxLayout { this };
    layout->setContentsMargins(9, 9, 9, 9);
    layout->addLayout(form);
    layout->addWidget(mNote);
    layout->addStretch(1);
    loadSettings();
}

void SuCppOutlinePreferencesPage::retranslateUi()
{
    mNote->setText(tr("Unchecked kinds disappear from every C/C++ Outline. The same values are "
                      "available from the Outline view's filter dialog."));
    mItems = SuCppOutlineFilters::items();
    for (int index = 0; index < mItems.size() && index < mChecks.size(); ++index)
    {
        mChecks.at(index)->setText(mItems.at(index).name);
    }
}

QString SuCppOutlinePreferencesPage::settingsGroup() const
{
    return QStringLiteral("cpp/outline");
}

QString SuCppOutlinePreferencesPage::name() const
{
    return tr("Outline");
}

bool SuCppOutlinePreferencesPage::matchesFilter(const QString& filterText) const
{
    QStringList terms { name(), tr("Outline filters"), tr("show or hide") };
    for (const SuOutlineFilterItem& item : mItems)
    {
        terms.append(item.name);
    }
    return terms.join(QLatin1Char(' ')).contains(filterText, Qt::CaseInsensitive);
}

void SuCppOutlinePreferencesPage::loadSettings()
{
    for (int index = 0; index < mItems.size() && index < mChecks.size(); ++index)
    {
        const QSignalBlocker blocker { mChecks.at(index) };
        mChecks.at(index)->setChecked(isOutlineFilterEnabled(QString { mItems.at(index).settingKey }));
    }
}

void SuCppOutlinePreferencesPage::writeFilter(const SuOutlineFilterItem& item, bool enabled)
{
    setOutlineFilterEnabled(QString { item.settingKey }, enabled);
    publish();
}

void SuCppOutlinePreferencesPage::publish()
{
    if (auto* topics = QcwTopicService::forApplication())
    {
        topics->publish(QString { SuOutlineFilterKeys::ChangedTopic });
    }
}

void SuCppOutlinePreferencesPage::restoreDefaults()
{
    for (int index = 0; index < mItems.size() && index < mChecks.size(); ++index)
    {
        const QSignalBlocker blocker { mChecks.at(index) };
        mChecks.at(index)->setChecked(true);
        setOutlineFilterEnabled(QString { mItems.at(index).settingKey }, true);
    }
    publish();
}

QT_END_NAMESPACE
