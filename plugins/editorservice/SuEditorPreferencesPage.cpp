// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuEditorPreferencesPage.h"

#include "SuEditorSettings.h"
#include "SuTextEncoding.h"

#include <QCheckBox>
#include <QComboBox>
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
    SuPreferencesPage { parent }
{
    auto* mainLayout = new QVBoxLayout { this };
    mainLayout->setContentsMargins(9, 9, 9, 9);
    mainLayout->setSpacing(9);

    mFontGroupBox = new QGroupBox { tr("Font"), this };
    mFontGroupBox->setObjectName(QStringLiteral("fontGroupBox"));
    auto* fontLayout = new QVBoxLayout { mFontGroupBox };

    auto* fontRow = new QHBoxLayout;
    mFontEdit = new QLineEdit { mFontGroupBox };
    mFontEdit->setObjectName(QStringLiteral("mFontEdit"));
    mFontEdit->setReadOnly(true);
    fontRow->addWidget(mFontEdit, 1);

    mFontButton = new QPushButton { tr("Select &Font..."), mFontGroupBox };
    mFontButton->setObjectName(QStringLiteral("fontButton"));
    fontRow->addWidget(mFontButton);

    mSystemFontButton = new QPushButton { tr("System Default"), mFontGroupBox };
    mSystemFontButton->setObjectName(QStringLiteral("defaultFontButton"));
    mSystemFontButton->setToolTip(tr("Reset to the system fixed-pitch font."));
    fontRow->addWidget(mSystemFontButton);

    fontLayout->addLayout(fontRow);

    mOnlyMonospacedFonts = new QCheckBox { tr("Only use monospaced fonts"), mFontGroupBox };
    mOnlyMonospacedFonts->setObjectName(QStringLiteral("onlyMonospacedFonts"));
    mOnlyMonospacedFonts->setToolTip(tr("Show only fixed-pitch families in the font dialog."));
    mOnlyMonospacedFonts->setChecked(true);
    fontLayout->addWidget(mOnlyMonospacedFonts);

    mainLayout->addWidget(mFontGroupBox);

    mInsertionGroupBox = new QGroupBox { tr("Insertion"), this };
    mInsertionGroupBox->setObjectName(QStringLiteral("insertGroupBox"));
    auto* insertionLayout = new QVBoxLayout { mInsertionGroupBox };

    mInsertSpaces = new QCheckBox { tr("Insert spaces instead of tabs"), mInsertionGroupBox };
    mInsertSpaces->setObjectName(QStringLiteral("mInsertSpaces"));
    mInsertSpaces->setChecked(true);
    insertionLayout->addWidget(mInsertSpaces);

    mTabWidth = new QSpinBox { mInsertionGroupBox };
    mTabWidth->setObjectName(QStringLiteral("mTabWidth"));
    mTabWidth->setSizePolicy(expandingFieldPolicy());
    mTabWidth->setMinimum(1);
    mTabWidth->setMaximum(16);
    mTabWidth->setSingleStep(1);
    mTabWidth->setValue(4);

    mTabWidthLabel = new QLabel { tr("Tab width:"), mInsertionGroupBox };
    auto* tabWidthForm = new QFormLayout;
    tabWidthForm->addRow(mTabWidthLabel, mTabWidth);
    insertionLayout->addLayout(tabWidthForm);

    mainLayout->addWidget(mInsertionGroupBox);

    mCompletionGroupBox = new QGroupBox { tr("Completion"), this };
    mCompletionGroupBox->setObjectName(QStringLiteral("completionGroupBox"));
    auto* completionLayout = new QVBoxLayout { mCompletionGroupBox };

    mAutoCompletion = new QCheckBox { tr("Show completion suggestions while typing"), mCompletionGroupBox };
    mAutoCompletion->setObjectName(QStringLiteral("mAutoCompletion"));
    mAutoCompletion->setChecked(true);
    completionLayout->addWidget(mAutoCompletion);

    mCompletionMinChars = new QSpinBox { mCompletionGroupBox };
    mCompletionMinChars->setObjectName(QStringLiteral("mCompletionMinChars"));
    mCompletionMinChars->setSizePolicy(expandingFieldPolicy());
    mCompletionMinChars->setMinimum(1);
    mCompletionMinChars->setMaximum(8);
    mCompletionMinChars->setValue(3);

    mCompletionMinCharsLabel = new QLabel { tr("Characters before suggesting a word:"), mCompletionGroupBox };
    auto* completionForm = new QFormLayout;
    completionForm->addRow(mCompletionMinCharsLabel, mCompletionMinChars);
    completionLayout->addLayout(completionForm);

    mainLayout->addWidget(mCompletionGroupBox);

    mVimGroupBox = new QGroupBox { tr("Vim"), this };
    mVimGroupBox->setObjectName(QStringLiteral("vimGroupBox"));
    auto* vimLayout = new QVBoxLayout { mVimGroupBox };

    mEnableVim = new QCheckBox { tr("Enable Vim mode"), mVimGroupBox };
    mEnableVim->setObjectName(QStringLiteral("enableVimMode"));
    mEnableVim->setToolTip(tr("Modal editing: the editor starts in NORMAL mode; Esc returns from INSERT."));
    vimLayout->addWidget(mEnableVim);

    mVimHint = new QLabel { tr("Off by default. Switching it on applies to every open editor from the "
                               "next key press; switching it off returns the editor to the normal typing mode."),
                            mVimGroupBox };
    mVimHint->setObjectName(QStringLiteral("vimHint"));
    mVimHint->setWordWrap(true);
    vimLayout->addWidget(mVimHint);

    mainLayout->addWidget(mVimGroupBox);

    mDisplayGroupBox = new QGroupBox { tr("Display"), this };
    mDisplayGroupBox->setObjectName(QStringLiteral("displayGroupBox"));
    auto* displayLayout = new QVBoxLayout { mDisplayGroupBox };

    mWordWrap = new QCheckBox { tr("Wrap long lines"), mDisplayGroupBox };
    mWordWrap->setObjectName(QStringLiteral("mWordWrap"));
    displayLayout->addWidget(mWordWrap);

    mShowWhitespace = new QCheckBox { tr("Show whitespace characters"), mDisplayGroupBox };
    mShowWhitespace->setObjectName(QStringLiteral("mShowWhitespace"));
    displayLayout->addWidget(mShowWhitespace);

    mLineNumbers = new QCheckBox { tr("Show line numbers"), mDisplayGroupBox };
    mLineNumbers->setObjectName(QStringLiteral("mLineNumbers"));
    mLineNumbers->setChecked(true);
    displayLayout->addWidget(mLineNumbers);

    mOverviewRuler = new QCheckBox { tr("Show the overview ruler"), mDisplayGroupBox };
    mOverviewRuler->setObjectName(QStringLiteral("mOverviewRuler"));
    mOverviewRuler->setChecked(true);
    displayLayout->addWidget(mOverviewRuler);

    mProblemsInline = new QCheckBox { tr("Show problems in the editor"), mDisplayGroupBox };
    mProblemsInline->setObjectName(QStringLiteral("mProblemsInline"));
    mProblemsInline->setChecked(true);
    displayLayout->addWidget(mProblemsInline);

    mProblemsGutter = new QCheckBox { tr("Show problem markers in the gutter"), mDisplayGroupBox };
    mProblemsGutter->setObjectName(QStringLiteral("mProblemsGutter"));
    mProblemsGutter->setChecked(true);
    displayLayout->addWidget(mProblemsGutter);

    mProblemLines = new QCheckBox { tr("Highlight error lines"), mDisplayGroupBox };
    mProblemLines->setObjectName(QStringLiteral("mProblemLines"));
    displayLayout->addWidget(mProblemLines);

    mInformationProblems = new QCheckBox { tr("Underline information and notes"), mDisplayGroupBox };
    mInformationProblems->setObjectName(QStringLiteral("mInformationProblems"));
    displayLayout->addWidget(mInformationProblems);

    mainLayout->addWidget(mDisplayGroupBox);

    mEncodingGroupBox = new QGroupBox { tr("File encodings"), this };
    mEncodingGroupBox->setObjectName(QStringLiteral("encodingGroupBox"));
    auto* encodingLayout = new QVBoxLayout { mEncodingGroupBox };

    mDefaultEncoding = new QComboBox { mEncodingGroupBox };
    mDefaultEncoding->setObjectName(QStringLiteral("defaultEncoding"));
    mDefaultEncodingLabel = new QLabel { tr("Default encoding:"), mEncodingGroupBox };
    auto* encodingForm = new QFormLayout;
    encodingForm->addRow(mDefaultEncodingLabel, mDefaultEncoding);
    encodingLayout->addLayout(encodingForm);

    mNewFileBom = new QCheckBox { tr("Write a BOM in new UTF-8 files"), mEncodingGroupBox };
    mNewFileBom->setObjectName(QStringLiteral("newFileBom"));
    mNewFileBom->setToolTip(tr("UTF-16 and UTF-32 files always start with a BOM."));
    encodingLayout->addWidget(mNewFileBom);

    mNewFileLineEnding = new QComboBox { mEncodingGroupBox };
    mNewFileLineEnding->setObjectName(QStringLiteral("newFileLineEnding"));
    mNewFileLineEnding->addItem(QStringLiteral("LF"), QStringLiteral("LF"));
    mNewFileLineEnding->addItem(QStringLiteral("CRLF"), QStringLiteral("CRLF"));
    mNewFileLineEndingLabel = new QLabel { tr("New file line ending:"), mEncodingGroupBox };
    auto* lineEndingForm = new QFormLayout;
    lineEndingForm->addRow(mNewFileLineEndingLabel, mNewFileLineEnding);
    encodingLayout->addLayout(lineEndingForm);

    mEncodingNote = new QLabel { tr("Existing files keep their detected encoding, BOM and line endings. "
                                    "These defaults apply to new files and to files without a BOM or "
                                    "declared encoding."),
                                 mEncodingGroupBox };
    mEncodingNote->setObjectName(QStringLiteral("encodingNote"));
    mEncodingNote->setWordWrap(true);
    encodingLayout->addWidget(mEncodingNote);

    mainLayout->addWidget(mEncodingGroupBox);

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
    connect(mShowWhitespace, &QCheckBox::toggled, this, [this](bool)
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
                            mInformationProblems, mEnableVim, mNewFileBom })
    {
        connect(box, &QCheckBox::toggled, this, [this](bool)
        {
            writeSettings();
        });
    }
    connect(mDefaultEncoding, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int)
    {
        writeSettings();
    });
    connect(mNewFileLineEnding, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int)
    {
        writeSettings();
    });

    populateEncodingCombo();
    loadSettings();
}

void SuEditorPreferencesPage::retranslateUi()
{
    mFontGroupBox->setTitle(tr("Font"));
    mFontButton->setText(tr("Select &Font..."));
    mSystemFontButton->setText(tr("System Default"));
    mSystemFontButton->setToolTip(tr("Reset to the system fixed-pitch font."));
    mOnlyMonospacedFonts->setText(tr("Only use monospaced fonts"));
    mOnlyMonospacedFonts->setToolTip(tr("Show only fixed-pitch families in the font dialog."));

    mInsertionGroupBox->setTitle(tr("Insertion"));
    mInsertSpaces->setText(tr("Insert spaces instead of tabs"));
    mTabWidthLabel->setText(tr("Tab width:"));

    mCompletionGroupBox->setTitle(tr("Completion"));
    mAutoCompletion->setText(tr("Show completion suggestions while typing"));
    mCompletionMinCharsLabel->setText(tr("Characters before suggesting a word:"));

    mVimGroupBox->setTitle(tr("Vim"));
    mEnableVim->setText(tr("Enable Vim mode"));
    mEnableVim->setToolTip(tr("Modal editing: the editor starts in NORMAL mode; Esc returns from INSERT."));
    mVimHint->setText(tr("Off by default. Switching it on applies to every open editor from the "
                         "next key press; switching it off returns the editor to the normal typing mode."));

    mDisplayGroupBox->setTitle(tr("Display"));
    mWordWrap->setText(tr("Wrap long lines"));
    mShowWhitespace->setText(tr("Show whitespace characters"));
    mLineNumbers->setText(tr("Show line numbers"));
    mOverviewRuler->setText(tr("Show the overview ruler"));
    mProblemsInline->setText(tr("Show problems in the editor"));
    mProblemsGutter->setText(tr("Show problem markers in the gutter"));
    mProblemLines->setText(tr("Highlight error lines"));
    mInformationProblems->setText(tr("Underline information and notes"));

    mEncodingGroupBox->setTitle(tr("File encodings"));
    mDefaultEncodingLabel->setText(tr("Default encoding:"));
    mNewFileBom->setText(tr("Write a BOM in new UTF-8 files"));
    mNewFileBom->setToolTip(tr("UTF-16 and UTF-32 files always start with a BOM."));
    mNewFileLineEndingLabel->setText(tr("New file line ending:"));
    mEncodingNote->setText(tr("Existing files keep their detected encoding, BOM and line endings. "
                              "These defaults apply to new files and to files without a BOM or "
                              "declared encoding."));
    populateEncodingCombo();

    // Recompute the font field's tooltip through its helper; it only reads the stored font
    // and leaves the control values untouched.
    updateFontDisplay();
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
                         mShowWhitespace->text(),
                         mLineNumbers->text(),
                         mOverviewRuler->text(),
                         mAutoCompletion->text(),
                         mProblemsInline->text(),
                         mProblemsGutter->text(),
                         mProblemLines->text(),
                         mInformationProblems->text(),
                         mNewFileBom->text(),
                         tr("Default encoding"),
                         tr("File encodings"),
                         tr("New file line ending"),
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
    const QSignalBlocker whitespaceBlocker { mShowWhitespace };
    const QSignalBlocker lineBlocker { mLineNumbers };
    const QSignalBlocker overviewBlocker { mOverviewRuler };
    const QSignalBlocker autoCompletionBlocker { mAutoCompletion };
    const QSignalBlocker completionCharsBlocker { mCompletionMinChars };
    const QSignalBlocker problemsInlineBlocker { mProblemsInline };
    const QSignalBlocker problemsGutterBlocker { mProblemsGutter };
    const QSignalBlocker problemLinesBlocker { mProblemLines };
    const QSignalBlocker informationBlocker { mInformationProblems };
    const QSignalBlocker defaultEncodingBlocker { mDefaultEncoding };
    const QSignalBlocker newFileBomBlocker { mNewFileBom };
    const QSignalBlocker newFileLineEndingBlocker { mNewFileLineEnding };

    mOnlyMonospacedFonts->setChecked(defaults.onlyMonospacedFonts);
    mEnableVim->setChecked(defaults.vim);
    mTabWidth->setValue(defaults.tabWidth);
    mInsertSpaces->setChecked(defaults.insertSpaces);
    mWordWrap->setChecked(defaults.wordWrap);
    mShowWhitespace->setChecked(defaults.showWhitespace);
    mLineNumbers->setChecked(defaults.lineNumbers);
    mOverviewRuler->setChecked(defaults.overviewRuler);
    mAutoCompletion->setChecked(defaults.autoCompletion);
    mCompletionMinChars->setValue(defaults.completionMinChars);
    mCompletionMinChars->setEnabled(defaults.autoCompletion);
    mProblemsInline->setChecked(defaults.problemsInline);
    mProblemsGutter->setChecked(defaults.problemGutter);
    mProblemLines->setChecked(defaults.problemLines);
    mInformationProblems->setChecked(defaults.informationProblems);
    mDefaultEncoding->setCurrentIndex(qMax(0, mDefaultEncoding->findData(defaults.defaultEncoding)));
    mNewFileBom->setChecked(defaults.newFileBom);
    mNewFileLineEnding->setCurrentIndex(qMax(0, mNewFileLineEnding->findData(defaults.newFileLineEnding)));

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
    const QSignalBlocker whitespaceBlocker { mShowWhitespace };
    const QSignalBlocker lineBlocker { mLineNumbers };
    const QSignalBlocker overviewBlocker { mOverviewRuler };
    const QSignalBlocker autoCompletionBlocker { mAutoCompletion };
    const QSignalBlocker completionCharsBlocker { mCompletionMinChars };
    const QSignalBlocker problemsInlineBlocker { mProblemsInline };
    const QSignalBlocker problemsGutterBlocker { mProblemsGutter };
    const QSignalBlocker problemLinesBlocker { mProblemLines };
    const QSignalBlocker informationBlocker { mInformationProblems };
    const QSignalBlocker defaultEncodingBlocker { mDefaultEncoding };
    const QSignalBlocker newFileBomBlocker { mNewFileBom };
    const QSignalBlocker newFileLineEndingBlocker { mNewFileLineEnding };

    mOnlyMonospacedFonts->setChecked(settings.onlyMonospacedFonts);
    mEnableVim->setChecked(settings.vim);
    mTabWidth->setValue(settings.tabWidth);
    mInsertSpaces->setChecked(settings.insertSpaces);
    mWordWrap->setChecked(settings.wordWrap);
    mShowWhitespace->setChecked(settings.showWhitespace);
    mLineNumbers->setChecked(settings.lineNumbers);
    mOverviewRuler->setChecked(settings.overviewRuler);
    mAutoCompletion->setChecked(settings.autoCompletion);
    mCompletionMinChars->setValue(settings.completionMinChars);
    mCompletionMinChars->setEnabled(settings.autoCompletion);
    mProblemsInline->setChecked(settings.problemsInline);
    mProblemsGutter->setChecked(settings.problemGutter);
    mProblemLines->setChecked(settings.problemLines);
    mInformationProblems->setChecked(settings.informationProblems);
    mDefaultEncoding->setCurrentIndex(qMax(0, mDefaultEncoding->findData(settings.defaultEncoding)));
    mNewFileBom->setChecked(settings.newFileBom);
    mNewFileLineEnding->setCurrentIndex(qMax(0, mNewFileLineEnding->findData(settings.newFileLineEnding)));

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

void SuEditorPreferencesPage::populateEncodingCombo()
{
    const QString current = mDefaultEncoding->currentData().toString();
    const QSignalBlocker blocker { mDefaultEncoding };
    mDefaultEncoding->clear();
    for (const QString& encoding : SuTextEncoding::availableEncodings())
    {
        mDefaultEncoding->addItem(SuTextEncoding::displayName(encoding), encoding);
    }
    const int index = mDefaultEncoding->findData(current);
    if (index >= 0)
    {
        mDefaultEncoding->setCurrentIndex(index);
    }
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
    settings.showWhitespace = mShowWhitespace->isChecked();
    settings.lineNumbers = mLineNumbers->isChecked();
    settings.overviewRuler = mOverviewRuler->isChecked();
    settings.autoCompletion = mAutoCompletion->isChecked();
    settings.completionMinChars = mCompletionMinChars->value();
    settings.problemsInline = mProblemsInline->isChecked();
    settings.problemGutter = mProblemsGutter->isChecked();
    settings.problemLines = mProblemLines->isChecked();
    settings.informationProblems = mInformationProblems->isChecked();
    settings.defaultEncoding = mDefaultEncoding->currentData().toString();
    settings.newFileBom = mNewFileBom->isChecked();
    settings.newFileLineEnding = mNewFileLineEnding->currentData().toString();

    SuEditorSettings::save(settings);
    SuEditorSettings::publishChanged();
}

QT_END_NAMESPACE
