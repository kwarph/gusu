// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuFindInFilesDialog.h"

#include "SuBuildService.h"
#include "SuEditor.h"
#include "SuEditorService.h"
#include "SuFindInFilesController.h"
#include "SuFindInFilesEngine.h"
#include "SuProject.h"
#include "SuProjectManager.h"
#include "SuProjectView.h"
#include "SuServices.h"

#include <QCheckBox>
#include <QCloseEvent>
#include <QCoreApplication>
#include <QDir>
#include <QEvent>
#include <QFileInfo>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QAction>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPushButton>
#include <QRadioButton>
#include <QRegularExpression>
#include <QSet>
#include <QSettings>
#include <QShowEvent>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QVBoxLayout>
#include <QcwSettings.h>
#include <QcwTabFolder.h>
#include <QcwView.h>
#include <QcwWindow.h>

#include <algorithm>

QT_BEGIN_NAMESPACE

namespace
{
constexpr auto QueryKey = "gusu/search/findInFiles/query";
constexpr auto CaseKey = "gusu/search/findInFiles/caseSensitive";
constexpr auto WordsKey = "gusu/search/findInFiles/wholeWords";
constexpr auto RegexKey = "gusu/search/findInFiles/regex";
constexpr auto IncludeKey = "gusu/search/findInFiles/include";
constexpr auto ExcludeKey = "gusu/search/findInFiles/exclude";
constexpr auto ScopeKey = "gusu/search/findInFiles/scope";
constexpr auto MaxMatchesKey = "gusu/search/findInFiles/maxMatches";
constexpr auto MaxFileSizeKey = "gusu/search/findInFiles/maxFileSizeMiB";
constexpr auto HistoryKey = "gusu/search/findInFiles/history";
constexpr int HistoryLimit = 10;

QString defaultExcludePatterns()
{
    return QStringLiteral("build/, out/, cmake-build-*/, CMakeFiles/");
}

QStringList splitGlobs(const QString& text)
{
    const QStringList parts = text.split(QRegularExpression(QStringLiteral("[,\\n]")), Qt::SkipEmptyParts);
    QStringList globs;
    for (const QString& part : parts)
    {
        const QString trimmed = part.trimmed();
        if (!trimmed.isEmpty())
        {
            globs.append(trimmed);
        }
    }
    return globs;
}

QString searchTitle(const QString& pattern)
{
    QString display = pattern.simplified();
    if (display.size() > 80)
    {
        display = display.left(77) + QStringLiteral("...");
    }
    return QCoreApplication::translate("SuFindInFilesDialog", "Find in Files: %1").arg(display);
}

QString cleanAbsolute(const QString& path)
{
    return QDir::cleanPath(QFileInfo { path }.absoluteFilePath());
}

} // namespace

SuFindInFilesDialog::SuFindInFilesDialog(QWidget* parent) :
    QDialog { parent }
{
    setObjectName(QStringLiteral("findInFilesDialog"));
    setWindowTitle(tr("Find in Files"));
    setModal(false);
    setAttribute(Qt::WA_DeleteOnClose);
    resize(680, 430);

    auto* layout = new QVBoxLayout { this };

    auto* form = new QFormLayout;
    mQueryEdit = new QLineEdit { this };
    mQueryEdit->setObjectName(QStringLiteral("findInFilesQuery"));
    mQueryEdit->setClearButtonEnabled(true);
    mQueryEdit->setPlaceholderText(tr("Text to find"));
    auto* queryRow = new QWidget { this };
    auto* queryLayout = new QHBoxLayout { queryRow };
    queryLayout->setContentsMargins(0, 0, 0, 0);
    queryLayout->setSpacing(6);
    queryLayout->addWidget(mQueryEdit, 1);
    
    mHistoryButton = new QPushButton { queryRow };
    mHistoryButton->setObjectName(QStringLiteral("findInFilesHistory"));
    mHistoryButton->setText(tr("History"));
    mHistoryButton->setToolTip(tr("Recent Find in Files searches"));
    mHistoryMenu = new QMenu { mHistoryButton };
    mHistoryButton->setMenu(mHistoryMenu);
    queryLayout->addWidget(mHistoryButton);
    mQueryLabel = new QLabel { tr("Search:"), this };
    form->addRow(mQueryLabel, queryRow);

    mIncludeEdit = new QLineEdit { this };
    mIncludeEdit->setObjectName(QStringLiteral("findInFilesInclude"));
    mIncludeEdit->setClearButtonEnabled(true);
    mIncludeEdit->setPlaceholderText(tr("e.g. *.cpp, *.h, src/**"));
    mIncludeLabel = new QLabel { tr("Files to include:"), this };
    form->addRow(mIncludeLabel, mIncludeEdit);

    mExcludeEdit = new QLineEdit { this };
    mExcludeEdit->setObjectName(QStringLiteral("findInFilesExclude"));
    mExcludeEdit->setClearButtonEnabled(true);
    mExcludeEdit->setPlaceholderText(tr("e.g. build/, **/*.generated.cpp"));
    mExcludeLabel = new QLabel { tr("Files to exclude:"), this };
    form->addRow(mExcludeLabel, mExcludeEdit);
    layout->addLayout(form);

    auto* options = new QHBoxLayout;
    mCaseCheck = new QCheckBox { tr("Match &case"), this };
    mCaseCheck->setObjectName(QStringLiteral("findInFilesCase"));
    mWordsCheck = new QCheckBox { tr("Whole &words"), this };
    mWordsCheck->setObjectName(QStringLiteral("findInFilesWholeWords"));
    mRegexCheck = new QCheckBox { tr("Regular &expression"), this };
    mRegexCheck->setObjectName(QStringLiteral("findInFilesRegex"));
    options->addWidget(mCaseCheck);
    options->addWidget(mWordsCheck);
    options->addWidget(mRegexCheck);
    options->addStretch(1);
    layout->addLayout(options);

    auto* limits = new QHBoxLayout;
    mMaxResultsLabel = new QLabel { tr("Max results:"), this };
    limits->addWidget(mMaxResultsLabel);
    mMaxMatchesSpin = new QSpinBox { this };
    mMaxMatchesSpin->setObjectName(QStringLiteral("findInFilesMaxMatches"));
    mMaxMatchesSpin->setRange(100, 200000);
    mMaxMatchesSpin->setSingleStep(1000);
    mMaxMatchesSpin->setValue(20000);
    limits->addWidget(mMaxMatchesSpin);
    limits->addSpacing(12);
    mMaxFileSizeLabel = new QLabel { tr("Max file size (MiB):"), this };
    limits->addWidget(mMaxFileSizeLabel);
    mMaxFileSizeSpin = new QSpinBox { this };
    mMaxFileSizeSpin->setObjectName(QStringLiteral("findInFilesMaxFileSize"));
    mMaxFileSizeSpin->setRange(1, 64);
    mMaxFileSizeSpin->setValue(8);
    limits->addWidget(mMaxFileSizeSpin);
    limits->addStretch(1);
    layout->addLayout(limits);

    mScopeBox = new QGroupBox { tr("Scope"), this };
    mScopeBox->setObjectName(QStringLiteral("findInFilesScopeBox"));
    auto* scopeLayout = new QGridLayout { mScopeBox };
    mScopeProjects = new QRadioButton { tr("Open &projects"), mScopeBox };
    mScopeProjects->setObjectName(QStringLiteral("findInFilesScopeProjects"));
    mScopeEnclosing = new QRadioButton { tr("&Enclosing project"), mScopeBox };
    mScopeEnclosing->setObjectName(QStringLiteral("findInFilesScopeEnclosing"));
    mScopeSelected = new QRadioButton { tr("&Selected resources"), mScopeBox };
    mScopeSelected->setObjectName(QStringLiteral("findInFilesScopeSelected"));
    mScopeEditors = new QRadioButton { tr("Files opened in &editors"), mScopeBox };
    mScopeEditors->setObjectName(QStringLiteral("findInFilesScopeEditors"));
    scopeLayout->addWidget(mScopeProjects, 0, 0);
    scopeLayout->addWidget(mScopeEnclosing, 0, 1);
    scopeLayout->addWidget(mScopeSelected, 1, 0);
    scopeLayout->addWidget(mScopeEditors, 1, 1);
    layout->addWidget(mScopeBox);

    mScopeLabel = new QLabel { this };
    mScopeLabel->setObjectName(QStringLiteral("findInFilesScope"));
    mScopeLabel->setWordWrap(true);
    layout->addWidget(mScopeLabel);

    mStatusLabel = new QLabel { this };
    mStatusLabel->setObjectName(QStringLiteral("findInFilesStatus"));
    mStatusLabel->setWordWrap(true);
    layout->addWidget(mStatusLabel);
    layout->addStretch(1);

    auto* buttons = new QHBoxLayout;
    buttons->addStretch(1);
    mSearchButton = new QPushButton { tr("Search"), this };
    mSearchButton->setObjectName(QStringLiteral("findInFilesSearch"));
    mSearchButton->setDefault(true);
    mReplaceButton = new QPushButton { tr("Replace"), this };
    mReplaceButton->setObjectName(QStringLiteral("findInFilesReplace"));
    mReplaceButton->setEnabled(false);
    mCancelButton = new QPushButton { tr("Cancel"), this };
    mCancelButton->setObjectName(QStringLiteral("findInFilesCancel"));
    mCancelButton->setEnabled(false);
    mCloseButton = new QPushButton { tr("Close"), this };
    mCloseButton->setObjectName(QStringLiteral("findInFilesClose"));
    buttons->addWidget(mSearchButton);
    buttons->addWidget(mReplaceButton);
    buttons->addWidget(mCancelButton);
    buttons->addWidget(mCloseButton);
    layout->addLayout(buttons);

    mController = new SuFindInFilesController(parent, this);
    // Search and Replace are two intents over the same query: Search shows a plain result in
    // the panel, Replace shows the same result with the panel's replacement field. Neither
    // writes a file here; the panel applies the entered text.
    connect(mSearchButton, &QPushButton::clicked, this, [this]()
    {
        startSearch(false);
    });
    connect(mReplaceButton, &QPushButton::clicked, this, [this]()
    {
        startSearch(true);
    });
    connect(mQueryEdit, &QLineEdit::returnPressed, this, [this]()
    {
        startSearch(false);
    });
    connect(mCancelButton, &QPushButton::clicked, mController, &SuFindInFilesController::cancel);
    connect(mCloseButton, &QPushButton::clicked, this, &SuFindInFilesDialog::close);
    connect(mScopeProjects, &QRadioButton::toggled, this, [this](bool checked)
    {
        if (checked)
        {
            updateScope();
        }
    });
    connect(mScopeEnclosing, &QRadioButton::toggled, this, [this](bool checked)
    {
        if (checked)
        {
            updateScope();
        }
    });
    connect(mScopeSelected, &QRadioButton::toggled, this, [this](bool checked)
    {
        if (checked)
        {
            updateScope();
        }
    });
    connect(mScopeEditors, &QRadioButton::toggled, this, [this](bool checked)
    {
        if (checked)
        {
            updateScope();
        }
    });
    connect(mController, &SuFindInFilesController::searchStarted, this, [this]()
    {
        setSearchUiRunning(true);
        setStatus(StatusKind::Searching);
    });
    connect(mController, &SuFindInFilesController::searchCancelling, this, [this]()
    {
        mCancelButton->setEnabled(false);
        mReplaceButton->setEnabled(false);
        setStatus(StatusKind::Cancelling);
    });
    connect(mController, &SuFindInFilesController::searchFinished, this, &SuFindInFilesDialog::handleFinished);
    connect(mController, &SuFindInFilesController::searchFailed, this, [this](const QString& message)
    {
        setSearchUiRunning(false);
        mReplaceButton->setEnabled(false);
        setStatus(StatusKind::Message, message);
    });
    connect(this, &QDialog::finished, this, [this]()
    {
        if (mController)
        {
            mController->cancel();
        }
    });

    loadSettings();
    updateScope();
    setSearchUiRunning(false);
    setStatus(StatusKind::Hint);
}

SuFindInFilesDialog::~SuFindInFilesDialog() = default;

void SuFindInFilesDialog::seedQueryFromCurrentEditor()
{
    auto* window = qobject_cast<QcwWindow*>(parentWidget());
    if (!window || !mQueryEdit)
    {
        return;
    }

    auto selectedText = [](QWidget* view)
    {
        auto* editor = qobject_cast<SuEditor*>(view);
        return editor ? editor->selectedText() : QString {};
    };

    // The shared folder holds the file tabs. It keeps its current tab while focus and the
    // window's current view move to Project/Problems/..., so it is the "current editor" the
    // user last worked in. Fall back to the current view for editors hosted elsewhere.
    QString selection;
    if (QcwTabFolder* folder = window->sharedFolder())
    {
        selection = selectedText(folder->currentWidget());
    }
    if (selection.isEmpty())
    {
        selection = selectedText(window->currentView());
    }

    // The search is line based: a multi-line selection can never match as a pattern, so keep
    // the previous query rather than seeding something that cannot be found.
    if (selection.isEmpty() || selection.contains(QLatin1Char { '\n' }))
    {
        return;
    }

    mQueryEdit->setText(selection);
    mQueryEdit->selectAll();
}

void SuFindInFilesDialog::showEvent(QShowEvent* event)
{
    QDialog::showEvent(event);
    updateScope();
    mQueryEdit->setFocus(Qt::OtherFocusReason);
    mQueryEdit->selectAll();
}

void SuFindInFilesDialog::changeEvent(QEvent* event)
{
    QDialog::changeEvent(event);
    if (event->type() == QEvent::LanguageChange)
    {
        retranslateUi();
    }
}

void SuFindInFilesDialog::retranslateUi()
{
    setWindowTitle(tr("Find in Files"));

    mQueryLabel->setText(tr("Search:"));
    mIncludeLabel->setText(tr("Files to include:"));
    mExcludeLabel->setText(tr("Files to exclude:"));
    mMaxResultsLabel->setText(tr("Max results:"));
    mMaxFileSizeLabel->setText(tr("Max file size (MiB):"));
    mScopeBox->setTitle(tr("Scope"));

    mQueryEdit->setPlaceholderText(tr("Text to find"));
    mIncludeEdit->setPlaceholderText(tr("e.g. *.cpp, *.h, src/**"));
    mExcludeEdit->setPlaceholderText(tr("e.g. build/, **/*.generated.cpp"));
    mHistoryButton->setText(tr("History"));
    mHistoryButton->setToolTip(tr("Recent Find in Files searches"));

    mCaseCheck->setText(tr("Match &case"));
    mWordsCheck->setText(tr("Whole &words"));
    mRegexCheck->setText(tr("Regular &expression"));
    mScopeProjects->setText(tr("Open &projects"));
    mScopeEnclosing->setText(tr("&Enclosing project"));
    mScopeSelected->setText(tr("&Selected resources"));
    mScopeEditors->setText(tr("Files opened in &editors"));

    mSearchButton->setText(tr("Search"));
    mReplaceButton->setText(tr("Replace"));
    mCancelButton->setText(tr("Cancel"));
    mCloseButton->setText(tr("Close"));

    retranslateHistoryMenu();
    updateScope();
    updateStatusText();
}

void SuFindInFilesDialog::closeEvent(QCloseEvent* event)
{
    if (mController && mController->isRunning())
    {
        mController->cancel();
    }
    QDialog::closeEvent(event);
}

void SuFindInFilesDialog::reject()
{
    if (mController && mController->isRunning())
    {
        mController->cancel();
    }
    QDialog::reject();
}

void SuFindInFilesDialog::rebuildHistoryMenu()
{
    if (!mHistoryMenu)
    {
        return;
    }

    mHistoryMenu->clear();
    mHistoryActions.clear();
    if (mHistory.isEmpty())
    {
        auto* empty = mHistoryMenu->addAction(tr("No recent searches"));
        empty->setEnabled(false);
        mHistoryActions.append(empty);
        return;
    }

    for (const HistoryEntry& entry : mHistory)
    {
        auto* action = mHistoryMenu->addAction(historyEntryLabel(entry));
        mHistoryActions.append(action);
        connect(action, &QAction::triggered, this, [this, entry]()
        {
            applyHistoryEntry(entry);
        });
    }
}

QString SuFindInFilesDialog::historyEntryLabel(const HistoryEntry& entry) const
{
    QString label = entry.query.simplified();
    if (label.size() > 60)
    {
        label = label.left(57) + QStringLiteral("...");
    }
    QStringList flags;
    if (entry.regex)
    {
        flags.append(tr("regex"));
    }
    if (entry.caseSensitive)
    {
        flags.append(tr("case"));
    }
    if (entry.wholeWords)
    {
        flags.append(tr("whole word"));
    }
    if (!flags.isEmpty())
    {
        label += QStringLiteral("  [%1]").arg(flags.join(QLatin1Char { ' ' }));
    }
    return label;
}

void SuFindInFilesDialog::retranslateHistoryMenu()
{
    if (!mHistoryMenu)
    {
        return;
    }

    if (mHistory.isEmpty())
    {
        if (mHistoryActions.size() == 1)
        {
            mHistoryActions.first()->setText(tr("No recent searches"));
        }
        return;
    }

    const qsizetype count = std::min(mHistoryActions.size(), mHistory.size());
    for (qsizetype index = 0; index < count; ++index)
    {
        mHistoryActions.at(index)->setText(historyEntryLabel(mHistory.at(index)));
    }
}

void SuFindInFilesDialog::applyHistoryEntry(const HistoryEntry& entry)
{
    mQueryEdit->setText(entry.query);
    mIncludeEdit->setText(entry.include);
    mExcludeEdit->setText(entry.exclude);
    mCaseCheck->setChecked(entry.caseSensitive);
    mWordsCheck->setChecked(entry.wholeWords);
    mRegexCheck->setChecked(entry.regex);
    mMaxMatchesSpin->setValue(entry.maxMatches);
    mMaxFileSizeSpin->setValue(entry.maxFileSize);
    setScopeSetting(entry.scope);
    updateScope();
    mQueryEdit->setFocus(Qt::OtherFocusReason);
    mQueryEdit->selectAll();
}

void SuFindInFilesDialog::loadHistory()
{
    mHistory.clear();
    const QSettings settings = QcwSettings::get();
    const QJsonDocument document = QJsonDocument::fromJson(settings.value(HistoryKey).toByteArray());
    if (!document.isArray())
    {
        return;
    }

    for (const QJsonValue& value : document.array())
    {
        if (!value.isObject())
        {
            continue;
        }
        const QJsonObject object = value.toObject();
        HistoryEntry entry;
        entry.query = object.value(QStringLiteral("query")).toString();
        if (entry.query.isEmpty())
        {
            continue;
        }
        entry.include = object.value(QStringLiteral("include")).toString();
        entry.exclude = object.value(QStringLiteral("exclude")).toString();
        entry.scope = object.value(QStringLiteral("scope")).toString();
        entry.caseSensitive = object.value(QStringLiteral("caseSensitive")).toBool();
        entry.wholeWords = object.value(QStringLiteral("wholeWords")).toBool();
        entry.regex = object.value(QStringLiteral("regex")).toBool();
        entry.maxMatches = object.value(QStringLiteral("maxMatches")).toInt(20000);
        entry.maxFileSize = object.value(QStringLiteral("maxFileSize")).toInt(8);
        mHistory.append(entry);
        if (mHistory.size() >= HistoryLimit)
        {
            break;
        }
    }
}

void SuFindInFilesDialog::saveHistory(const HistoryEntry& entry)
{
    const auto same = [](const HistoryEntry& left, const HistoryEntry& right)
    {
        return left.query == right.query && left.include == right.include && left.exclude == right.exclude &&
               left.scope == right.scope && left.caseSensitive == right.caseSensitive &&
               left.wholeWords == right.wholeWords && left.regex == right.regex;
    };

    mHistory.erase(std::remove_if(mHistory.begin(), mHistory.end(),
                                  [&](const HistoryEntry& existing)
    {
        return same(existing, entry);
    }),
                   mHistory.end());
    mHistory.prepend(entry);
    while (mHistory.size() > HistoryLimit)
    {
        mHistory.removeLast();
    }

    QJsonArray array;
    for (const HistoryEntry& value : mHistory)
    {
        QJsonObject object;
        object.insert(QStringLiteral("query"), value.query);
        object.insert(QStringLiteral("include"), value.include);
        object.insert(QStringLiteral("exclude"), value.exclude);
        object.insert(QStringLiteral("scope"), value.scope);
        object.insert(QStringLiteral("caseSensitive"), value.caseSensitive);
        object.insert(QStringLiteral("wholeWords"), value.wholeWords);
        object.insert(QStringLiteral("regex"), value.regex);
        object.insert(QStringLiteral("maxMatches"), value.maxMatches);
        object.insert(QStringLiteral("maxFileSize"), value.maxFileSize);
        array.append(object);
    }

    QSettings settings = QcwSettings::get();
    settings.setValue(HistoryKey, QJsonDocument { array }.toJson(QJsonDocument::Compact));
    rebuildHistoryMenu();
}

void SuFindInFilesDialog::startSearch(bool replace)
{
    if (mController->isRunning())
    {
        return;
    }

    updateScope();
    if (mRoots.isEmpty() && mFiles.isEmpty())
    {
        setStatus(StatusKind::NoFiles);
        return;
    }

    const QString pattern = mQueryEdit->text();
    if (pattern.isEmpty())
    {
        setStatus(StatusKind::EmptyQuery);
        mQueryEdit->setFocus(Qt::OtherFocusReason);
        return;
    }

    if (mRegexCheck->isChecked())
    {
        QRegularExpression expression { pattern };
        if (!expression.isValid())
        {
            setStatus(StatusKind::InvalidRegex, expression.errorString());
            mQueryEdit->setFocus(Qt::OtherFocusReason);
            return;
        }
    }

    SuFindInFilesQuery query;
    query.pattern = pattern;
    query.caseSensitive = mCaseCheck->isChecked();
    query.wholeWords = mWordsCheck->isChecked();
    query.regex = mRegexCheck->isChecked();
    query.maxMatches = mMaxMatchesSpin->value();
    query.maxFileBytes = qint64(mMaxFileSizeSpin->value()) * 1024 * 1024;
    query.roots = mRoots;
    query.files = mFiles;
    query.excludedDirectories = buildDirectories();
    query.includeGlobs = splitGlobs(mIncludeEdit->text());
    query.excludeGlobs = splitGlobs(mExcludeEdit->text());

    saveSettings();
    setSearchUiRunning(true);
    setStatus(StatusKind::Searching);

    SuSearchOptions options;
    options.transform = replace ? SuSearchTransform::Replace : SuSearchTransform::None;
    options.regex = query.regex;
    mController->start(query, searchTitle(pattern), options);
    if (!mController->isRunning())
    {
        setSearchUiRunning(false);
    }
}

void SuFindInFilesDialog::loadSettings()
{
    const QSettings settings = QcwSettings::get();
    mQueryEdit->setText(settings.value(QueryKey).toString());
    mCaseCheck->setChecked(settings.value(CaseKey, false).toBool());
    mWordsCheck->setChecked(settings.value(WordsKey, false).toBool());
    mRegexCheck->setChecked(settings.value(RegexKey, false).toBool());
    mMaxMatchesSpin->setValue(settings.value(MaxMatchesKey, 20000).toInt());
    mMaxFileSizeSpin->setValue(settings.value(MaxFileSizeKey, 8).toInt());
    mIncludeEdit->setText(settings.value(IncludeKey).toString());
    mExcludeEdit->setText(settings.value(ExcludeKey, defaultExcludePatterns()).toString());
    setScopeSetting(settings.value(ScopeKey, QStringLiteral("projects")).toString());
}

void SuFindInFilesDialog::saveSettings()
{
    QSettings settings = QcwSettings::get();
    settings.setValue(QueryKey, mQueryEdit->text());
    settings.setValue(CaseKey, mCaseCheck->isChecked());
    settings.setValue(WordsKey, mWordsCheck->isChecked());
    settings.setValue(RegexKey, mRegexCheck->isChecked());
    settings.setValue(MaxMatchesKey, mMaxMatchesSpin->value());
    settings.setValue(MaxFileSizeKey, mMaxFileSizeSpin->value());
    settings.setValue(IncludeKey, mIncludeEdit->text());
    settings.setValue(ExcludeKey, mExcludeEdit->text());
    settings.setValue(ScopeKey, scopeSetting());
    HistoryEntry entry;
    entry.query = mQueryEdit->text();
    entry.include = mIncludeEdit->text();
    entry.exclude = mExcludeEdit->text();
    entry.scope = scopeSetting();
    entry.caseSensitive = mCaseCheck->isChecked();
    entry.wholeWords = mWordsCheck->isChecked();
    entry.regex = mRegexCheck->isChecked();
    entry.maxMatches = mMaxMatchesSpin->value();
    entry.maxFileSize = mMaxFileSizeSpin->value();
    saveHistory(entry);
}

void SuFindInFilesDialog::updateScope()
{
    const QStringList projects = openProjectRoots();
    const QString enclosing = enclosingProjectRoot();
    const QStringList selected = projectViewSelectedPaths();
    const QStringList editors = openEditorFiles();

    const bool projectAvailable = !projects.isEmpty();
    const bool enclosingAvailable = !enclosing.isEmpty();
    const bool selectedAvailable = !selected.isEmpty();
    const bool editorAvailable = !editors.isEmpty();

    mScopeProjects->setEnabled(projectAvailable);
    mScopeEnclosing->setEnabled(enclosingAvailable);
    mScopeSelected->setEnabled(selectedAvailable);
    mScopeEditors->setEnabled(editorAvailable);

    const auto select = [](QRadioButton* button)
    {
        const QSignalBlocker blocker { button };
        button->setChecked(true);
    };

    // A persisted scope can become unavailable between sessions; fall back to the first scope
    // that has something to search rather than leaving the dialog in a dead state.
    const Scope scope = currentScope();
    const bool available = (scope == Scope::OpenProjects && projectAvailable) ||
                           (scope == Scope::EnclosingProject && enclosingAvailable) ||
                           (scope == Scope::SelectedResources && selectedAvailable) ||
                           (scope == Scope::OpenEditors && editorAvailable);
    if (!available)
    {
        if (projectAvailable)
        {
            select(mScopeProjects);
        }
        else if (editorAvailable)
        {
            select(mScopeEditors);
        }
        else if (selectedAvailable)
        {
            select(mScopeSelected);
        }
        else if (enclosingAvailable)
        {
            select(mScopeEnclosing);
        }
    }

    mRoots.clear();
    mFiles.clear();
    switch (currentScope())
    {
    case Scope::OpenProjects:
        mRoots = projects;
        mScopeLabel->setText(tr("Open projects: %1").arg(mRoots.size()));
        break;
    case Scope::EnclosingProject:
        if (!enclosing.isEmpty())
        {
            mRoots = { enclosing };
        }
        mScopeLabel->setText(enclosing.isEmpty() ? tr("The current editor belongs to no project.") :
                                                   tr("Enclosing project: %1").arg(enclosing));
        break;
    case Scope::SelectedResources:
        mRoots = selectedRootsFrom(selected);
        mFiles = selectedFilesFrom(selected);
        mScopeLabel->setText(tr("Selected resources: %1").arg(selected.size()));
        break;
    case Scope::OpenEditors:
        mFiles = editors;
        mScopeLabel->setText(tr("Files opened in editors: %1").arg(mFiles.size()));
        break;
    }

    QStringList tooltip = mRoots;
    tooltip += mFiles;
    mScopeLabel->setToolTip(tooltip.join(QLatin1Char { '\n' }));

    if (mController && !mController->isRunning())
    {
        const bool hasScope = !mRoots.isEmpty() || !mFiles.isEmpty();
        mSearchButton->setEnabled(hasScope);
        mReplaceButton->setEnabled(hasScope);
    }
}

SuFindInFilesDialog::Scope SuFindInFilesDialog::currentScope() const
{
    if (mScopeEnclosing->isChecked())
    {
        return Scope::EnclosingProject;
    }
    if (mScopeSelected->isChecked())
    {
        return Scope::SelectedResources;
    }
    if (mScopeEditors->isChecked())
    {
        return Scope::OpenEditors;
    }
    return Scope::OpenProjects;
}

QString SuFindInFilesDialog::scopeSetting() const
{
    switch (currentScope())
    {
    case Scope::EnclosingProject:
        return QStringLiteral("enclosing");
    case Scope::SelectedResources:
        return QStringLiteral("selected");
    case Scope::OpenEditors:
        return QStringLiteral("editors");
    case Scope::OpenProjects:
    default:
        return QStringLiteral("projects");
    }
}

void SuFindInFilesDialog::setScopeSetting(const QString& value)
{
    QRadioButton* target = mScopeProjects;
    if (value == QLatin1String("enclosing"))
    {
        target = mScopeEnclosing;
    }
    else if (value == QLatin1String("selected"))
    {
        target = mScopeSelected;
    }
    else if (value == QLatin1String("editors"))
    {
        target = mScopeEditors;
    }

    const QSignalBlocker blocker { target };
    target->setChecked(true);
}

QStringList SuFindInFilesDialog::openProjectRoots() const
{
    QStringList candidates;
    for (SuProject* project : projectManager->allProjects())
    {
        if (project && project->isOpened() && !project->location().isEmpty())
        {
            const QString location = cleanAbsolute(project->location());
            if (!location.isEmpty() && !candidates.contains(location))
            {
                candidates.append(location);
            }
        }
    }

    std::sort(candidates.begin(), candidates.end(), [](const QString& left, const QString& right)
    {
        return left.size() == right.size() ? left < right : left.size() < right.size();
    });

    QStringList roots;
    for (const QString& candidate : candidates)
    {
        bool nested = false;
        for (const QString& root : roots)
        {
            if (candidate == root || candidate.startsWith(root + QLatin1Char { '/' }))
            {
                nested = true;
                break;
            }
        }
        if (!nested)
        {
            roots.append(candidate);
        }
    }
    return roots;
}

QString SuFindInFilesDialog::enclosingProjectRoot() const
{
    auto* window = qobject_cast<QcwWindow*>(parentWidget());
    if (!window)
    {
        return {};
    }

    auto* editor = qobject_cast<SuEditor*>(window->currentView());
    if (!editor || editor->filePath().isEmpty())
    {
        return {};
    }

    SuProject* project = projectManager->containingProject(editor->filePath());
    return project ? cleanAbsolute(project->location()) : QString {};
}

QStringList SuFindInFilesDialog::projectViewSelectedPaths() const
{
    auto* window = qobject_cast<QcwWindow*>(parentWidget());
    if (!window)
    {
        return {};
    }

    for (QcwView* view : window->allViews())
    {
        if (auto* projectView = qobject_cast<SuProjectView*>(view))
        {
            return projectView->selectedPaths();
        }
    }
    return {};
}

QStringList SuFindInFilesDialog::buildDirectories() const
{
    QStringList directories;
    auto* build = SuServices::get<SuBuildService>();
    if (!build)
    {
        return directories;
    }

    for (SuProject* project : projectManager->allProjects())
    {
        if (!project || !project->isOpened())
        {
            continue;
        }

        QString error;
        const SuBuildRequest request = build->requestForProject(project->name(), SuBuildAction::Build, &error);
        if (error.isEmpty() && !request.configuration.buildDirectory.isEmpty())
        {
            const QString directory = cleanAbsolute(request.configuration.buildDirectory);
            const QString projectRoot = cleanAbsolute(project->location());
            if (!directory.isEmpty() && directory != projectRoot && !directories.contains(directory))
            {
                directories.append(directory);
            }
        }
    }
    return directories;
}

QStringList SuFindInFilesDialog::openEditorFiles() const
{
    QStringList files;
    if (auto* editors = SuServices::get<SuEditorService>())
    {
        for (SuEditor* editor : editors->openEditors())
        {
            if (editor && !editor->filePath().isEmpty())
            {
                const QString path = cleanAbsolute(editor->filePath());
                if (!files.contains(path))
                {
                    files.append(path);
                }
            }
        }
    }
    return files;
}

QStringList SuFindInFilesDialog::selectedRootsFrom(const QStringList& paths) const
{
    QStringList roots;
    for (const QString& path : paths)
    {
        const QFileInfo info { path };
        if (info.isDir())
        {
            const QString clean = cleanAbsolute(path);
            if (!roots.contains(clean))
            {
                roots.append(clean);
            }
        }
    }
    return roots;
}

QStringList SuFindInFilesDialog::selectedFilesFrom(const QStringList& paths) const
{
    QStringList files;
    for (const QString& path : paths)
    {
        const QFileInfo info { path };
        if (info.isFile())
        {
            const QString clean = cleanAbsolute(path);
            if (!files.contains(clean))
            {
                files.append(clean);
            }
        }
    }
    return files;
}

void SuFindInFilesDialog::setSearchUiRunning(bool running)
{
    const bool hasScope = !mRoots.isEmpty() || !mFiles.isEmpty();
    mSearchButton->setEnabled(!running && hasScope);
    mReplaceButton->setEnabled(!running && hasScope);
    mCancelButton->setEnabled(running);
}

void SuFindInFilesDialog::setStatus(StatusKind kind, const QString& detail, bool truncated, int skippedFiles)
{
    mStatus = StatusState { kind, detail, truncated, skippedFiles };
    updateStatusText();
}

void SuFindInFilesDialog::updateStatusText()
{
    if (!mStatusLabel)
    {
        return;
    }

    QString text;
    switch (mStatus.kind)
    {
    case StatusKind::Hint:
        text = tr("Choose a scope and press Search or Replace.");
        break;
    case StatusKind::Searching:
        text = tr("Searching...");
        break;
    case StatusKind::Cancelling:
        text = tr("Cancelling...");
        break;
    case StatusKind::NoFiles:
        text = tr("No files to search in this scope.");
        break;
    case StatusKind::EmptyQuery:
        text = tr("Enter the text to find.");
        break;
    case StatusKind::InvalidRegex:
        text = tr("Invalid regular expression: %1").arg(mStatus.detail);
        break;
    case StatusKind::Cancelled:
        text = tr("Search cancelled.");
        break;
    case StatusKind::Failed:
        text = tr("Search failed: %1").arg(mStatus.detail);
        break;
    case StatusKind::Finished:
        text = mStatus.truncated ? tr("Search finished at the match limit.") : tr("Search finished.");
        if (mStatus.skippedFiles > 0)
        {
            text += QLatin1Char { ' ' } + tr("%1 file(s) skipped.").arg(mStatus.skippedFiles);
        }
        break;
    case StatusKind::Message:
        text = mStatus.detail;
        break;
    }
    mStatusLabel->setText(text);
}

void SuFindInFilesDialog::handleFinished(const SuFindInFilesFinish& finish)
{
    updateScope();
    setSearchUiRunning(false);

    switch (finish.end.reason)
    {
    case SuSearchEnd::Reason::Cancelled:
        setStatus(StatusKind::Cancelled);
        break;
    case SuSearchEnd::Reason::Failed:
        setStatus(StatusKind::Failed, finish.end.message);
        break;
    case SuSearchEnd::Reason::Completed:
    default:
        setStatus(StatusKind::Finished, QString(), finish.end.truncated, finish.end.skippedFiles);
        break;
    }
}

QT_END_NAMESPACE
