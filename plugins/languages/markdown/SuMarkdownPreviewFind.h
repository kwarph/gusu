// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"

#include <QObject>
#include <QRegularExpression>

QT_BEGIN_NAMESPACE

class QTimer;
class SuFindBar;
class SuHtmlView;

/**
 * @class SuMarkdownPreviewFind
 * @brief Find behavior for the rendered Markdown preview.
 *
 * @details The preview is read-only, so it has its own find strip and its own match list. It
 * mirrors the shared SuFindController's literal/regex, case and whole-word options and status
 * line, but it never offers Replace. The search itself (text index, match rectangles and the
 * highlight overlay) lives in SuHtmlView; this class keeps the strip state and the current-match
 * cursor. The editor routes Find, Find Next and Find Previous here when the preview pane owns the
 * focus (or preview-only mode is active).
 */
class GUSU_EXPORT SuMarkdownPreviewFind : public QObject
{
    Q_OBJECT
public:
    SuMarkdownPreviewFind(SuHtmlView* viewer, SuFindBar* findBar, QObject* parent = nullptr);
    ~SuMarkdownPreviewFind() override;

    void showFind();
    void findNext();
    void findPrevious();
    void updateMatches();

    /// Recomputes matches after the preview document was rebuilt while the strip is visible.
    void refreshIfVisible();
    void closeFindBar();

    int matchCount() const;
    int currentMatchIndex() const;

private:
    QRegularExpression patternExpression() const;
    void selectMatch(int index);
    void seedFromSelection();

    SuHtmlView* mViewer { nullptr };
    SuFindBar* mFindBar { nullptr };
    QTimer* mRefreshTimer { nullptr };
    int mCurrentMatch { -1 };
};

QT_END_NAMESPACE
