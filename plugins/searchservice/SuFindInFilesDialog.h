// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <QDialog>
#include <QStringList>

QT_BEGIN_NAMESPACE

class QCheckBox;
class QAction;
class QEvent;
class QGroupBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QRadioButton;
class QSpinBox;
class QToolButton;
class QMenu;
class QShowEvent;
class QCloseEvent;
class SuFindInFilesController;
struct SuFindInFilesFinish;

/**
 * @class SuFindInFilesDialog
 * @brief The modeless per-window Find in Files dialog.
 *
 * @details The dialog owns the query fields, the last-query persistence and one
 * SuFindInFilesController. It never reads project files itself; the controller snapshots the
 * open project roots and modified buffers, and the scanner runs on a worker thread. Closing
 * the dialog cancels its running search (the controller destructor joins the worker).
 *
 * Search and Replace are two intents over the same query: Search shows a plain result in the
 * Search Results panel, Replace shows the same result with the panel's replacement field. The
 * dialog never writes a file; applying the entered text is the panel's job.
 */
class SuFindInFilesDialog : public QDialog
{
    Q_OBJECT
public:
    explicit SuFindInFilesDialog(QWidget* parent = nullptr);
    ~SuFindInFilesDialog() override;

    /**
     * @brief Replaces the query field with the selection of the window's current editor.
     * @details The active editor tab counts as the current editor even while another view
     * (Project, Problems, ...) owns the window's current view, which is the usual state when
     * Find in Files is invoked from a menu or a shortcut after clicking a project file. A
     * multi-line selection is ignored because the search is line based; the previous query
     * stays in that case. Called by the service on every invocation, including a re-raised
     * dialog.
     */
    void seedQueryFromCurrentEditor();

protected:
    void changeEvent(QEvent* event) override;
    void showEvent(QShowEvent* event) override;
    void closeEvent(QCloseEvent* event) override;
    void reject() override;

private:
    enum class Scope
    {
        OpenProjects,
        EnclosingProject,
        SelectedResources,
        OpenEditors
    };

    enum class StatusKind
    {
        Hint,
        Searching,
        Cancelling,
        NoFiles,
        EmptyQuery,
        InvalidRegex,
        Cancelled,
        Failed,
        Finished,
        Message
    };

    void startSearch(bool replace);
    void loadSettings();
    void saveSettings();
    void updateScope();
    Scope currentScope() const;
    QString scopeSetting() const;
    void setScopeSetting(const QString& value);
    QStringList openProjectRoots() const;
    QString enclosingProjectRoot() const;
    QStringList projectViewSelectedPaths() const;
    QStringList openEditorFiles() const;
    QStringList buildDirectories() const;
    QStringList selectedRootsFrom(const QStringList& paths) const;
    QStringList selectedFilesFrom(const QStringList& paths) const;
    struct HistoryEntry
    {
        QString query;
        QString include;
        QString exclude;
        QString scope;
        bool caseSensitive { false };
        bool wholeWords { false };
        bool regex { false };
        int maxMatches { 20000 };
        int maxFileSize { 8 };
    };
    struct StatusState
    {
        StatusKind kind { StatusKind::Hint };
        QString detail;
        bool truncated { false };
        int skippedFiles { 0 };
    };

    void rebuildHistoryMenu();
    void retranslateHistoryMenu();
    QString historyEntryLabel(const HistoryEntry& entry) const;
    void applyHistoryEntry(const HistoryEntry& entry);
    void loadHistory();
    void saveHistory(const HistoryEntry& entry);
    void setSearchUiRunning(bool running);
    void setStatus(StatusKind kind, const QString& detail = QString(), bool truncated = false,
                   int skippedFiles = 0);
    void updateStatusText();
    void retranslateUi();
    void handleFinished(const SuFindInFilesFinish& finish);

    QLineEdit* mQueryEdit { nullptr };
    QLineEdit* mIncludeEdit { nullptr };
    QLineEdit* mExcludeEdit { nullptr };
    QCheckBox* mCaseCheck { nullptr };
    QCheckBox* mWordsCheck { nullptr };
    QCheckBox* mRegexCheck { nullptr };
    QRadioButton* mScopeProjects { nullptr };
    QRadioButton* mScopeEnclosing { nullptr };
    QRadioButton* mScopeSelected { nullptr };
    QRadioButton* mScopeEditors { nullptr };
    QSpinBox* mMaxMatchesSpin { nullptr };
    QSpinBox* mMaxFileSizeSpin { nullptr };
    QPushButton* mHistoryButton { nullptr };
    QMenu* mHistoryMenu { nullptr };
    QList<QAction*> mHistoryActions;
    QLabel* mQueryLabel { nullptr };
    QLabel* mIncludeLabel { nullptr };
    QLabel* mExcludeLabel { nullptr };
    QLabel* mMaxResultsLabel { nullptr };
    QLabel* mMaxFileSizeLabel { nullptr };
    QGroupBox* mScopeBox { nullptr };
    QLabel* mScopeLabel { nullptr };
    QLabel* mStatusLabel { nullptr };
    QPushButton* mSearchButton { nullptr };
    QPushButton* mReplaceButton { nullptr };
    QPushButton* mCancelButton { nullptr };
    QPushButton* mCloseButton { nullptr };
    SuFindInFilesController* mController { nullptr };
    QStringList mRoots;
    QStringList mFiles;
    QList<HistoryEntry> mHistory;
    StatusState mStatus;
};

QT_END_NAMESPACE
