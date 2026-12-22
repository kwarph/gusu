// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuVcsColorsPreferencesPage.h"
#include "SuColorScheme.h"

#include <QApplication>
#include <QColorDialog>
#include <QFormLayout>
#include <QVBoxLayout>
#include <QGroupBox>
#include <QLabel>
#include <QPushButton>

QT_BEGIN_NAMESPACE

namespace
{
const QList<SuColorRole> kRoles { SuColorRole::VcsNew, SuColorRole::VcsModified, SuColorRole::VcsRenamed,
                                  SuColorRole::VcsDeleted, SuColorRole::VcsConflicted };
} // namespace

SuVcsColorsPreferencesPage::SuVcsColorsPreferencesPage(QWidget* parent) :
    SuPreferencesPage { parent }
{
    // The swatches are buttons, but a bare hex value does not tell a first-time user that.
    // Keep them in a titled group with an explanation and make every swatch look clickable.
    mColorsGroup = new QGroupBox { tr("Version control colors"), this };
    mColorsGroup->setObjectName(QStringLiteral("vcsColorsGroup"));
    auto* colorsLayout = new QVBoxLayout { mColorsGroup };
    colorsLayout->setSpacing(9);

    mColorsHint =
        new QLabel { tr("These colors mark new, modified, renamed, deleted and conflicted files in the project "
                        "tree, editor tabs and Changes view. Click a color swatch to choose a new color."),
                     mColorsGroup };
    mColorsHint->setObjectName(QStringLiteral("vcsColorsHint"));
    mColorsHint->setWordWrap(true);
    auto* form = new QFormLayout;
    for (const SuColorRole role : kRoles)
    {
        auto* button = new QPushButton { mColorsGroup };
        button->setObjectName(QStringLiteral("vcsColorButton_%1").arg(SuColorScheme::id(role)));
        button->setMinimumWidth(140);
        button->setCursor(Qt::PointingHandCursor);
        button->setToolTip(tr("Click to choose a color."));
        connect(button, &QPushButton::clicked, this, [this, role]()
        {
            for (const ColorRow& row : mRows)
            {
                if (row.role == static_cast<int>(role))
                {
                    chooseColor(row);
                    break;
                }
            }
        });
        auto* label = new QLabel { SuColorScheme::label(role), mColorsGroup };
        form->addRow(label, button);
        mRows.append({ static_cast<int>(role), button, label });
    }
    colorsLayout->addWidget(mColorsHint);
    colorsLayout->addLayout(form);

    auto* layout = new QVBoxLayout { this };
    layout->setContentsMargins(9, 9, 9, 9);
    layout->addWidget(mColorsGroup);
    layout->addStretch(1);
    loadSettings();
}

void SuVcsColorsPreferencesPage::retranslateUi()
{
    mColorsGroup->setTitle(tr("Version control colors"));
    mColorsHint->setText(tr("These colors mark new, modified, renamed, deleted and conflicted files in the "
                            "project tree, editor tabs and Changes view. Click a color swatch to choose a "
                            "new color."));
    for (ColorRow& row : mRows)
    {
        if (row.label)
        {
            row.label->setText(SuColorScheme::label(static_cast<SuColorRole>(row.role)));
        }
        if (row.button)
        {
            row.button->setToolTip(tr("Click to choose a color."));
        }
    }
}

QString SuVcsColorsPreferencesPage::settingsGroup() const
{
    return QStringLiteral("appearance/version-control");
}

QString SuVcsColorsPreferencesPage::name() const
{
    return tr("Version Control");
}

bool SuVcsColorsPreferencesPage::matchesFilter(const QString& filterText) const
{
    QStringList terms { name(), tr("colors"), tr("version control colors") };
    for (const SuColorRole role : kRoles)
    {
        terms.append(SuColorScheme::label(role));
    }
    return terms.join(QLatin1Char(' ')).contains(filterText, Qt::CaseInsensitive);
}

void SuVcsColorsPreferencesPage::updateButton(const ColorRow& row)
{
    if (!row.button)
    {
        return;
    }
    const QColor color = SuColorScheme::color(static_cast<SuColorRole>(row.role));
    row.button->setText(color.name(QColor::HexRgb));
    row.button->setStyleSheet(
        QStringLiteral("background-color: %1; color: %2;")
            .arg(color.name(), color.lightness() < 128 ? QStringLiteral("white") : QStringLiteral("black")));
}

void SuVcsColorsPreferencesPage::chooseColor(const ColorRow& row)
{
    const auto role = static_cast<SuColorRole>(row.role);
    const QColor chosen = QColorDialog::getColor(SuColorScheme::color(role), this, SuColorScheme::label(role));
    if (!chosen.isValid())
    {
        return;
    }
    SuColorScheme::setColor(role, chosen);
    updateButton(row);
    for (QWidget* widget : QApplication::allWidgets())
    {
        widget->update();
    }
}

void SuVcsColorsPreferencesPage::loadSettings()
{
    for (ColorRow& row : mRows)
    {
        updateButton(row);
    }
}

void SuVcsColorsPreferencesPage::restoreDefaults()
{
    for (const SuColorRole role : kRoles)
    {
        SuColorScheme::clearColor(role);
    }
    loadSettings();
    for (QWidget* widget : QApplication::allWidgets())
    {
        widget->update();
    }
}

QT_END_NAMESPACE
