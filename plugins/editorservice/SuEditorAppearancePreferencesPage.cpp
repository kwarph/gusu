// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuEditorAppearancePreferencesPage.h"

#include "SuColorScheme.h"
#include "SuEditorSettings.h"
#include "SuEditorThemeManager.h"

#include <QApplication>
#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QLabel>
#include <QPushButton>
#include <QSignalBlocker>
#include <QVBoxLayout>

QT_BEGIN_NAMESPACE

namespace
{
const QList<SuColorRole> kRoles {
    SuColorRole::ProblemError, SuColorRole::ProblemWarning, SuColorRole::ProblemInfo, SuColorRole::ProblemNote,
    SuColorRole::SearchMatch,  SuColorRole::SearchCurrent,  SuColorRole::Occurrence,
};
} // namespace

SuEditorAppearancePreferencesPage::SuEditorAppearancePreferencesPage(QWidget* parent) :
    SuPreferencesPage { parent }
{
    mThemeGroup = new QGroupBox { tr("Syntax theme"), this };
    auto* themeForm = new QFormLayout { mThemeGroup };
    mFollowUi = new QCheckBox { tr("Follow the UI theme"), mThemeGroup };
    mFollowUi->setObjectName(QStringLiteral("followUiTheme"));
    mFollowUi->setToolTip(tr("Use the Light/Dark syntax theme that matches the current UI palette."));
    themeForm->addRow(mFollowUi);

    mLightTheme = new QComboBox { mThemeGroup };
    mLightTheme->setObjectName(QStringLiteral("editorLightTheme"));
    mDarkTheme = new QComboBox { mThemeGroup };
    mDarkTheme->setObjectName(QStringLiteral("editorDarkTheme"));
    mCurrentTheme = new QComboBox { mThemeGroup };
    mCurrentTheme->setObjectName(QStringLiteral("editorCurrentTheme"));
    mLightThemeLabel = new QLabel { tr("Light theme:"), mThemeGroup };
    mDarkThemeLabel = new QLabel { tr("Dark theme:"), mThemeGroup };
    mCurrentThemeLabel = new QLabel { tr("Theme (when not following):"), mThemeGroup };
    themeForm->addRow(mLightThemeLabel, mLightTheme);
    themeForm->addRow(mDarkThemeLabel, mDarkTheme);
    themeForm->addRow(mCurrentThemeLabel, mCurrentTheme);

    // The swatches are buttons, but a bare hex value does not tell a first-time user that.
    // Keep them in a titled group with an explanation and make every swatch look clickable.
    mColorsGroup = new QGroupBox { tr("Problem and search colors"), this };
    mColorsGroup->setObjectName(QStringLiteral("semanticColorsGroup"));
    auto* colorsLayout = new QVBoxLayout { mColorsGroup };
    colorsLayout->setSpacing(9);

    mColorsHint =
        new QLabel { tr("These colors mark errors, warnings, search matches and occurrences in the editor "
                        "and Problems view. Click a color swatch to choose a new color."),
                     mColorsGroup };
    mColorsHint->setObjectName(QStringLiteral("semanticColorsHint"));
    mColorsHint->setWordWrap(true);
    auto* form = new QFormLayout;
    for (const SuColorRole role : kRoles)
    {
        const QString id = SuColorScheme::id(role);
        auto* button = new QPushButton { mColorsGroup };
        button->setObjectName(QStringLiteral("colorButton_%1").arg(id));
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
        label->setObjectName(QStringLiteral("colorLabel_%1").arg(id));
        form->addRow(label, button);
        mRows.append({ static_cast<int>(role), button, label });
    }
    colorsLayout->addWidget(mColorsHint);
    colorsLayout->addLayout(form);

    auto* layout = new QVBoxLayout { this };
    layout->setContentsMargins(9, 9, 9, 9);
    layout->setSpacing(9);
    layout->addWidget(mThemeGroup);
    layout->addWidget(mColorsGroup);
    layout->addStretch(1);

    const QStringList themes = SuEditorThemeManager::instance().themeNames();
    for (QComboBox* combo : { mLightTheme, mDarkTheme, mCurrentTheme })
    {
        combo->addItems(themes);
    }
    connect(mFollowUi, &QCheckBox::toggled, this, [this](bool follow)
    {
        SuEditorThemeManager::instance().setFollowUi(follow);
        updateThemeControls();
    });
    connect(mLightTheme, &QComboBox::currentTextChanged, this, [](const QString& name)
    {
        SuEditorThemeManager::instance().setLightThemeName(name);
    });
    connect(mDarkTheme, &QComboBox::currentTextChanged, this, [](const QString& name)
    {
        SuEditorThemeManager::instance().setDarkThemeName(name);
    });
    connect(mCurrentTheme, &QComboBox::currentTextChanged, this, [](const QString& name)
    {
        SuEditorThemeManager::instance().setCurrentThemeName(name);
    });

    loadSettings();
}

void SuEditorAppearancePreferencesPage::retranslateUi()
{
    mThemeGroup->setTitle(tr("Syntax theme"));
    mFollowUi->setText(tr("Follow the UI theme"));
    mFollowUi->setToolTip(tr("Use the Light/Dark syntax theme that matches the current UI palette."));
    mLightThemeLabel->setText(tr("Light theme:"));
    mDarkThemeLabel->setText(tr("Dark theme:"));
    mCurrentThemeLabel->setText(tr("Theme (when not following):"));

    mColorsGroup->setTitle(tr("Problem and search colors"));
    mColorsHint->setText(tr("These colors mark errors, warnings, search matches and occurrences in the editor "
                            "and Problems view. Click a color swatch to choose a new color."));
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

QString SuEditorAppearancePreferencesPage::settingsGroup() const
{
    return QStringLiteral("appearance/editor");
}

QString SuEditorAppearancePreferencesPage::name() const
{
    return tr("Editor");
}

bool SuEditorAppearancePreferencesPage::matchesFilter(const QString& filterText) const
{
    QStringList terms { name(), tr("colors"), tr("problem and search colors") };
    for (const SuColorRole role : kRoles)
    {
        terms.append(SuColorScheme::label(role));
    }
    return terms.join(QLatin1Char(' ')).contains(filterText, Qt::CaseInsensitive);
}

void SuEditorAppearancePreferencesPage::updateButton(const ColorRow& row)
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

void SuEditorAppearancePreferencesPage::chooseColor(const ColorRow& row)
{
    const auto role = static_cast<SuColorRole>(row.role);
    const QColor chosen = QColorDialog::getColor(SuColorScheme::color(role), this, SuColorScheme::label(role));
    if (!chosen.isValid())
    {
        return;
    }
    SuColorScheme::setColor(role, chosen);
    updateButton(row);
    publish();
}

void SuEditorAppearancePreferencesPage::publish()
{
    SuEditorSettings::publishChanged();
    for (QWidget* widget : QApplication::allWidgets())
    {
        widget->update();
    }
}

void SuEditorAppearancePreferencesPage::updateThemeControls()
{
    const bool follow = mFollowUi && mFollowUi->isChecked();
    mLightTheme->setEnabled(follow);
    mDarkTheme->setEnabled(follow);
    mCurrentTheme->setEnabled(!follow);
}

void SuEditorAppearancePreferencesPage::loadThemeSettings()
{
    const SuEditorThemeManager& manager = SuEditorThemeManager::instance();
    const QSignalBlocker followBlocker { mFollowUi };
    const QSignalBlocker lightBlocker { mLightTheme };
    const QSignalBlocker darkBlocker { mDarkTheme };
    const QSignalBlocker currentBlocker { mCurrentTheme };
    mFollowUi->setChecked(manager.followUi());
    mLightTheme->setCurrentText(manager.lightThemeName());
    mDarkTheme->setCurrentText(manager.darkThemeName());
    mCurrentTheme->setCurrentText(manager.currentThemeName());
    updateThemeControls();
}

void SuEditorAppearancePreferencesPage::loadSettings()
{
    loadThemeSettings();
    for (ColorRow& row : mRows)
    {
        updateButton(row);
    }
}

void SuEditorAppearancePreferencesPage::restoreDefaults()
{
    SuEditorThemeManager::instance().restoreDefaults();
    for (const SuColorRole role : kRoles)
    {
        SuColorScheme::clearColor(role);
    }
    loadSettings();
    publish();
}

QT_END_NAMESPACE
