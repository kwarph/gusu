// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuEditorPreferencesPage.h"

#include "SuEditorSettings.h"

#include <QCheckBox>
#include <QFontDialog>
#include <QFontInfo>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QVBoxLayout>

QT_BEGIN_NAMESPACE

namespace
{
// The tab-width and completion-threshold fields read better when they fill the row instead of
// staying at the spin box's narrow size hint.
QSizePolicy expandingFieldPolicy()
{
    return QSizePolicy { QSizePolicy::Expanding, QSizePolicy::Fixed };
}
} // namespace

SuEditorPreferencesPage::SuEditorPreferencesPage(QWidget* parent) :
    QcwPreferencesPage { parent }
{
    auto* mainLayout = new QVBoxLayout { this };
    mainLayout->setContentsMargins(9, 9, 9, 9);
    mainLayout->setSpacing(9);

    auto* fontGroupBox = new QGroupBox { tr("Font"), this };
    fontGroupBox->setObjectName(QStringLiteral("fontGroupBox"));
    auto* fontLayout = new QVBoxLayout { fontGroupBox };

    auto* fontRow = new QHBoxLayout;
    mFontEdit = new QLineEdit { fontGroupBox };
    mFontEdit->setObjectName(QStringLiteral("mFontEdit"));
    mFontEdit->setReadOnly(true);
    fontRow->addWidget(mFontEdit, 1);

    mFontButton = new QPushButton { tr("Select &Font..."), fontGroupBox };
    mFontButton->setObjectName(QStringLiteral("fontButton"));
    fontRow->addWidget(mFontButton);

    mSystemFontButton = new QPushButton { tr("System Default"), fontGroupBox };
    mSystemFontButton->setObjectName(QStringLiteral("defaultFontButton"));
    mSystemFontButton->setToolTip(tr("Reset to the system fixed-pitch font."));
    fontRow->addWidget(mSystemFontButton);

    fontLayout->addLayout(fontRow);

    mOnlyMonospacedFonts = new QCheckBox { tr("Only use monospaced fonts"), fontGroupBox };
    mOnlyMonospacedFonts->setObjectName(QStringLiteral("onlyMonospacedFonts"));
    mOnlyMonospacedFonts->setToolTip(tr("Show only fixed-pitch families in the font dialog."));
    mOnlyMonospacedFonts->setChecked(true);
    fontLayout->addWidget(mOnlyMonospacedFonts);

    mainLayout->addWidget(fontGroupBox);

    auto* insertGroupBox = new QGroupBox { tr("Insertion"), this };
    insertGroupBox->setObjectName(QStringLiteral("insertGroupBox"));
    auto* insertionLayout = new QVBoxLayout { insertGroupBox };

    mInsertSpaces = new QCheckBox { tr("Insert spaces instead of tabs"), insertGroupBox };
    mInsertSpaces->setObjectName(QStringLiteral("mInsertSpaces"));
    mInsertSpaces->setChecked(true);
    insertionLayout->addWidget(mInsertSpaces);

    mTabWidth = new QSpinBox { insertGroupBox };
    mTabWidth->setObjectName(QStringLiteral("mTabWidth"));
    mTabWidth->setSizePolicy(expandingFieldPolicy());
    mTabWidth->setMinimum(1);
    mTabWidth->setMaximum(16);
    mTabWidth->setSingleStep(1);
    mTabWidth->setValue(4);

    auto* tabWidthForm = new QFormLayout;
    tabWidthForm->addRow(tr("Tab width:"), mTabWidth);
    insertionLayout->addLayout(tabWidthForm);

    mainLayout->addWidget(insertGroupBox);

    auto* completionGroupBox = new QGroupBox { tr("Completion"), this };
    completionGroupBox->setObjectName(QStringLiteral("completionGroupBox"));
    auto* completionLayout = new QVBoxLayout { completionGroupBox };

    mAutoCompletion = new QCheckBox { tr("Show completion suggestions while typing"), completionGroupBox };
    mAutoCompletion->setObjectName(QStringLiteral("mAutoCompletion"));
    mAutoCompletion->setChecked(true);
    completionLayout->addWidget(mAutoCompletion);

    mCompletionMinChars = new QSpinBox { completionGroupBox };
    mCompletionMinChars->setObjectName(QStringLiteral("mCompletionMinChars"));
    mCompletionMinChars->setSizePolicy(expandingFieldPolicy());
    mCompletionMinChars->setMinimum(1);
    mCompletionMinChars->setMaximum(8);
    mCompletionMinChars->setValue(3);

    auto* completionForm = new QFormLayout;
    completionForm->addRow(tr("Characters before suggesting a word:"), mCompletionMinChars);
    completionLayout->addLayout(completionForm);

    mainLayout->addWidget(completionGroupBox);

    auto* vimGroupBox = new QGroupBox { tr("Vim"), this };
    vimGroupBox->setObjectName(QStringLiteral("vimGroupBox"));
    auto* vimLayout = new QVBoxLayout { vimGroupBox };

    mEnableVim = new QCheckBox { tr("Enable Vim mode"), vimGroupBox };
    mEnableVim->setObjectName(QStringLiteral("enableVimMode"));
    mEnableVim->setToolTip(tr("Modal editing: the editor starts in NORMAL mode; Esc returns from INSERT."));
    vimLayout->addWidget(mEnableVim);

    auto* vimHint = new QLabel { tr("Off by default. Switching it on applies to every open editor from the "
                                    "next key press; switching it off returns the editor to the normal typing mode."),
                                 vimGroupBox };
    vimHint->setObjectName(QStringLiteral("vimHint"));
    vimHint->setWordWrap(true);
    vimLayout->addWidget(vimHint);

    mainLayout->addWidget(vimGroupBox);

    auto* displayGroupBox = new QGroupBox { tr("Display"), this };
    displayGroupBox->setObjectName(QStringLiteral("displayGroupBox"));
    auto* displayLayout = new QVBoxLayout { displayGroupBox };

    mWordWrap = new QCheckBox { tr("Wrap long lines"), displayGroupBox };
    mWordWrap->setObjectName(QStringLiteral("mWordWrap"));
    displayLayout->addWidget(mWordWrap);

    mLineNumbers = new QCheckBox { tr("Show line numbers"), displayGroupBox };
    mLineNumbers->setObjectName(QStringLiteral("mLineNumbers"));
    mLineNumbers->setChecked(true);
    displayLayout->addWidget(mLineNumbers);

    mOverviewRuler = new QCheckBox { tr("Show the overview ruler"), displayGroupBox };
    mOverviewRuler->setObjectName(QStringLiteral("mOverviewRuler"));
    mOverviewRuler->setChecked(true);
    displayLayout->addWidget(mOverviewRuler);

    mProblemsInline = new QCheckBox { tr("Show problems in the editor"), displayGroupBox };
    mProblemsInline->setObjectName(QStringLiteral("mProblemsInline"));
    mProblemsInline->setChecked(true);
    displayLayout->addWidget(mProblemsInline);

    mProblemsGutter = new QCheckBox { tr("Show problem markers in the gutter"), displayGroupBox };
    mProblemsGutter->setObjectName(QStringLiteral("mProblemsGutter"));
    mProblemsGutter->setChecked(true);
    displayLayout->addWidget(mProblemsGutter);

    mProblemLines = new QCheckBox { tr("Highlight error lines"), displayGroupBox };
    mProblemLines->setObjectName(QStringLiteral("mProblemLines"));
    displayLayout->addWidget(mProblemLines);

    mInformationProblems = new QCheckBox { tr("Underline information and notes"), displayGroupBox };
    mInformationProblems->setObjectName(QStringLiteral("mInformationProblems"));
    displayLayout->addWidget(mInformationProblems);

    mainLayout->addWidget(displayGroupBox);

    mainLayout->addStretch(1);

    connect(mFontButton, &QPushButton::clicked, this, &SuEditorPreferencesPage::chooseFont);
    connect(mSystemFontButton, &QPushButton::clicked, this, &SuEditorPreferencesPage::useSystemFont);
    connect(mOnlyMonospacedFonts, &QCheckBox::toggled, this, [this](bool)
    {
        writeSettings();
    });
    connect(mTabWidth, &QSpinBox::valueChanged, this, [this](int)
    {
        writeSettings();
    });
    connect(mInsertSpaces, &QCheckBox::toggled, this, [this](bool)
    {
        writeSettings();
    });
    connect(mWordWrap, &QCheckBox::toggled, this, [this](bool)
    {
        writeSettings();
    });
    connect(mLineNumbers, &QCheckBox::toggled, this, [this](bool)
    {
        writeSettings();
    });
    connect(mAutoCompletion, &QCheckBox::toggled, mCompletionMinChars, &QWidget::setEnabled);
    connect(mCompletionMinChars, &QSpinBox::valueChanged, this, [this](int)
    {
        writeSettings();
    });
    for (QCheckBox* box : { mAutoCompletion, mOverviewRuler, mProblemsInline, mProblemsGutter, mProblemLines,
                            mInformationProblems, mEnableVim })
    {
        connect(box, &QCheckBox::toggled, this, [this](bool)
        {
            writeSettings();
        });
    }

    loadSettings();
}

QString SuEditorPreferencesPage::settingsGroup() const
{
    return QStringLiteral("editor");
}

QString SuEditorPreferencesPage::name() const
{
    return tr("Editor");
}

bool SuEditorPreferencesPage::matchesFilter(const QString& filterText) const
{
    return QStringList { name(),
                         mFontEdit->text(),
                         mOnlyMonospacedFonts->text(),
                         mEnableVim->text(),
                         mInsertSpaces->text(),
                         mWordWrap->text(),
                         mLineNumbers->text(),
                         mOverviewRuler->text(),
                         mAutoCompletion->text(),
                         mProblemsInline->text(),
                         mProblemsGutter->text(),
                         mProblemLines->text(),
                         mInformationProblems->text(),
                         tr("Font"),
                         tr("Select font"),
                         tr("System default"),
                         tr("Tab width"),
                         tr("Characters before suggesting a word") }
        .join(QLatin1Char(' '))
        .contains(filterText, Qt::CaseInsensitive);
}

void SuEditorPreferencesPage::restoreDefaults()
{
    const SuEditorSettings defaults = SuEditorSettings::defaults();
    const QSignalBlocker monospacedBlocker { mOnlyMonospacedFonts };
    const QSignalBlocker vimBlocker { mEnableVim };
    const QSignalBlocker tabBlocker { mTabWidth };
    const QSignalBlocker spacesBlocker { mInsertSpaces };
    const QSignalBlocker wrapBlocker { mWordWrap };
    const QSignalBlocker lineBlocker { mLineNumbers };
    const QSignalBlocker overviewBlocker { mOverviewRuler };
    const QSignalBlocker autoCompletionBlocker { mAutoCompletion };
    const QSignalBlocker completionCharsBlocker { mCompletionMinChars };
    const QSignalBlocker problemsInlineBlocker { mProblemsInline };
    const QSignalBlocker problemsGutterBlocker { mProblemsGutter };
    const QSignalBlocker problemLinesBlocker { mProblemLines };
    const QSignalBlocker informationBlocker { mInformationProblems };

    mOnlyMonospacedFonts->setChecked(defaults.onlyMonospacedFonts);
    mEnableVim->setChecked(defaults.vim);
    mTabWidth->setValue(defaults.tabWidth);
    mInsertSpaces->setChecked(defaults.insertSpaces);
    mWordWrap->setChecked(defaults.wordWrap);
    mLineNumbers->setChecked(defaults.lineNumbers);
    mOverviewRuler->setChecked(defaults.overviewRuler);
    mAutoCompletion->setChecked(defaults.autoCompletion);
    mCompletionMinChars->setValue(defaults.completionMinChars);
    mCompletionMinChars->setEnabled(defaults.autoCompletion);
    mProblemsInline->setChecked(defaults.problemsInline);
    mProblemsGutter->setChecked(defaults.problemGutter);
    mProblemLines->setChecked(defaults.problemLines);
    mInformationProblems->setChecked(defaults.informationProblems);

    SuEditorSettings::save(defaults);
    SuEditorSettings::publishChanged();
    updateFontDisplay();
}

void SuEditorPreferencesPage::loadSettings()
{
    const SuEditorSettings settings = SuEditorSettings::load();

    const QSignalBlocker monospacedBlocker { mOnlyMonospacedFonts };
    const QSignalBlocker vimBlocker { mEnableVim };
    const QSignalBlocker tabBlocker { mTabWidth };
    const QSignalBlocker spacesBlocker { mInsertSpaces };
    const QSignalBlocker wrapBlocker { mWordWrap };
    const QSignalBlocker lineBlocker { mLineNumbers };
    const QSignalBlocker overviewBlocker { mOverviewRuler };
    const QSignalBlocker autoCompletionBlocker { mAutoCompletion };
    const QSignalBlocker completionCharsBlocker { mCompletionMinChars };
    const QSignalBlocker problemsInlineBlocker { mProblemsInline };
    const QSignalBlocker problemsGutterBlocker { mProblemsGutter };
    const QSignalBlocker problemLinesBlocker { mProblemLines };
    const QSignalBlocker informationBlocker { mInformationProblems };

    mOnlyMonospacedFonts->setChecked(settings.onlyMonospacedFonts);
    mEnableVim->setChecked(settings.vim);
    mTabWidth->setValue(settings.tabWidth);
    mInsertSpaces->setChecked(settings.insertSpaces);
    mWordWrap->setChecked(settings.wordWrap);
    mLineNumbers->setChecked(settings.lineNumbers);
    mOverviewRuler->setChecked(settings.overviewRuler);
    mAutoCompletion->setChecked(settings.autoCompletion);
    mCompletionMinChars->setValue(settings.completionMinChars);
    mCompletionMinChars->setEnabled(settings.autoCompletion);
    mProblemsInline->setChecked(settings.problemsInline);
    mProblemsGutter->setChecked(settings.problemGutter);
    mProblemLines->setChecked(settings.problemLines);
    mInformationProblems->setChecked(settings.informationProblems);

    updateFontDisplay();
}

void SuEditorPreferencesPage::chooseFont()
{
    QFontDialog::FontDialogOptions options;
    if (mOnlyMonospacedFonts->isChecked())
    {
        // The family filter only exists in QFontDialog's own dialog; a native one ignores it.
        options = QFontDialog::DontUseNativeDialog | QFontDialog::MonospacedFonts;
    }

    const SuEditorSettings current = SuEditorSettings::load();
    bool accepted = false;
    const QFont selected =
        QFontDialog::getFont(&accepted, current.resolvedFont(), this, tr("Select Editor Font"), options);
    if (!accepted || selected.family().isEmpty())
    {
        return;
    }

    // A font change is one settings write: every open editor reloads it through the topic.
    SuEditorSettings settings = SuEditorSettings::load();
    settings.font = selected.toString();
    SuEditorSettings::save(settings);
    SuEditorSettings::publishChanged();
    updateFontDisplay();
}

void SuEditorPreferencesPage::useSystemFont()
{
    SuEditorSettings settings = SuEditorSettings::load();
    settings.font.clear();
    SuEditorSettings::save(settings);
    SuEditorSettings::publishChanged();
    updateFontDisplay();
}

void SuEditorPreferencesPage::updateFontDisplay()
{
    const SuEditorSettings settings = SuEditorSettings::load();
    const QFont font = settings.resolvedFont();
    const QFontInfo info { font };

    QString text = info.family();
    if (info.pointSize() > 0)
    {
        text += QStringLiteral(" %1").arg(info.pointSize());
    }
    mFontEdit->setText(text);
    mFontEdit->setCursorPosition(0);
    mFontEdit->setToolTip(settings.font.isEmpty() ? tr("System default fixed-pitch font: %1").arg(font.toString())
                                                  : font.toString());
}

void SuEditorPreferencesPage::writeSettings()
{
    // The font itself is written by chooseFont()/useSystemFont(); loading the current values
    // keeps it (and any key this page does not own) intact while the controls below change.
    SuEditorSettings settings = SuEditorSettings::load();
    settings.onlyMonospacedFonts = mOnlyMonospacedFonts->isChecked();
    settings.vim = mEnableVim->isChecked();
    settings.tabWidth = mTabWidth->value();
    settings.insertSpaces = mInsertSpaces->isChecked();
    settings.wordWrap = mWordWrap->isChecked();
    settings.lineNumbers = mLineNumbers->isChecked();
    settings.overviewRuler = mOverviewRuler->isChecked();
    settings.autoCompletion = mAutoCompletion->isChecked();
    settings.completionMinChars = mCompletionMinChars->value();
    settings.problemsInline = mProblemsInline->isChecked();
    settings.problemGutter = mProblemsGutter->isChecked();
    settings.problemLines = mProblemLines->isChecked();
    settings.informationProblems = mInformationProblems->isChecked();

    SuEditorSettings::save(settings);
    SuEditorSettings::publishChanged();
}

QT_END_NAMESPACE
