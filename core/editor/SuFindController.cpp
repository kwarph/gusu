// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuFindController.h"

#include "SuFindBar.h"
#include "SuSearchResultApplier.h"
#include "SuTextSearch.h"
#include "SuTextViewer.h"

#include <QRegularExpression>
#include <QTextBlock>
#include <QTextDocument>
#include <QTimer>

QT_BEGIN_NAMESPACE

namespace
{

// Enough for a large console while keeping a pathological pattern from building an unbounded
// cursor list on every pause in the output.
constexpr int MaxFindMatches = 20000;
constexpr int FindRefreshMs = 150;

/// Applies the case shape of @p matched to @p replacement. All-upper and all-lower matches
/// convert the whole replacement; a capitalized match only capitalizes its first letter.
QString applyPreservedCase(const QString& matched, QString replacement)
{
    bool hasUpper = false;
    bool hasLower = false;
    bool firstCased = false;
    bool firstIsUpper = false;
    bool laterUpper = false;
    for (const QChar character : matched)
    {
        if (!character.isLetter())
        {
            continue;
        }

        const bool upper = character.isUpper();
        hasUpper = hasUpper || upper;
        hasLower = hasLower || !upper;
        if (!firstCased)
        {
            firstCased = true;
            firstIsUpper = upper;
        }
        else if (upper)
        {
            laterUpper = true;
        }
    }

    if (hasUpper && !hasLower)
    {
        return replacement.toUpper();
    }
    if (hasLower && !hasUpper)
    {
        return replacement.toLower();
    }
    if (firstIsUpper && !laterUpper)
    {
        for (int index = 0; index < replacement.size(); ++index)
        {
            if (replacement.at(index).isLetter())
            {
                replacement[index] = replacement.at(index).toUpper();
                break;
            }
        }
    }
    return replacement;
}

} // namespace

class SuFindControllerPrivate
{
public:
    SuFindControllerPrivate(SuTextViewer* viewer, SuFindBar* findBar);

    /// The bar's pattern compiled as a regular expression; literal mode escapes it.
    QRegularExpression patternExpression() const;

    /// Collects matches for @p expression, which may be a literal escaped pattern.
    QList<QTextCursor> collectMatches(const QRegularExpression& expression) const;

    /// The replacement for one match: regex group expansion plus Preserve Case.
    QString replacementFor(const QRegularExpression& expression, const QTextCursor& match) const;

    /// The match that exactly covers the viewer's selection, or -1 when the selection is not
    /// one of the current matches.
    int matchAtSelection() const;
    void selectMatch(int index);

    /// Copies a short single-line selection into the pattern field; shared by Ctrl+F and Ctrl+R.
    void seedFromSelection();

public:
    SuTextViewer* viewer { nullptr };
    SuFindBar* findBar { nullptr };
    QTimer* refreshTimer { nullptr };
    QList<QTextCursor> matches;
    int currentMatch { -1 };
};

// -----------------------------------------------------------------------------

SuFindController::SuFindController(SuTextViewer* viewer, SuFindBar* findBar, QObject* parent) :
    QObject { parent }, impl { new SuFindControllerPrivate { viewer, findBar } }
{
    if (!impl->viewer || !impl->findBar)
    {
        return;
    }

    impl->refreshTimer = new QTimer { this };
    impl->refreshTimer->setSingleShot(true);
    impl->refreshTimer->setInterval(FindRefreshMs);
    connect(impl->refreshTimer, &QTimer::timeout, this, &SuFindController::updateMatches);

    findBar->setReplaceEnabled(!viewer->isReadOnly());

    connect(impl->findBar, &SuFindBar::findNextRequested, this, &SuFindController::findNext);
    connect(impl->findBar, &SuFindBar::findPreviousRequested, this, &SuFindController::findPrevious);
    connect(impl->findBar, &SuFindBar::replaceCurrentRequested, this, &SuFindController::replaceCurrent);
    connect(impl->findBar, &SuFindBar::replaceAllRequested, this, &SuFindController::replaceAll);
    connect(impl->findBar, &SuFindBar::closeRequested, this, &SuFindController::closeFindBar);
    connect(impl->findBar, &SuFindBar::patternChanged, this, [this]()
    {
        impl->refreshTimer->start();
    });

    // Output appended while the bar is open changes the match list too; the debounce keeps a
    // build log from rescanning the console on every line.
    connect(viewer, &SuTextViewer::textChanged, this, [this]()
    {
        if (impl->findBar->isVisible())
        {
            impl->refreshTimer->start();
        }
    });
}

SuFindController::~SuFindController()
{
    delete impl;
}

void SuFindController::showFind()
{
    if (!impl->viewer || !impl->findBar)
    {
        return;
    }

    impl->findBar->setReplaceEnabled(!impl->viewer->isReadOnly());
    impl->seedFromSelection();
    impl->findBar->showFind();
    updateMatches();
}

void SuFindController::showReplace()
{
    if (!impl->viewer || !impl->findBar)
    {
        return;
    }
    if (impl->viewer->isReadOnly())
    {
        showFind();
        return;
    }

    impl->findBar->setReplaceEnabled(true);
    // Replace searches for the same text Find does, so Ctrl+R seeds the pattern field from the
    // selection exactly like Ctrl+F; otherwise the user has to retype the word they just selected.
    impl->seedFromSelection();
    impl->findBar->showReplace();
    updateMatches();
}

void SuFindController::closeFindBar()
{
    if (!impl->viewer || !impl->findBar)
    {
        return;
    }

    if (impl->refreshTimer)
    {
        impl->refreshTimer->stop();
    }

    impl->findBar->hide();
    impl->matches.clear();
    impl->currentMatch = -1;
    impl->viewer->setFocus(Qt::OtherFocusReason);
}

void SuFindController::findNext()
{
    if (impl->matches.isEmpty())
    {
        updateMatches();
    }

    if (impl->matches.isEmpty())
    {
        return;
    }

    int next = impl->currentMatch;
    if (next < 0)
    {
        const int position = impl->viewer->textCursor().position();
        next = 0;
        for (int index = 0; index < impl->matches.size(); ++index)
        {
            if (impl->matches.at(index).selectionStart() >= position)
            {
                next = index;
                break;
            }
        }
    }
    else
    {
        next = (next + 1) % impl->matches.size();
    }

    impl->selectMatch(next);
}

void SuFindController::findPrevious()
{
    if (impl->matches.isEmpty())
    {
        updateMatches();
    }

    if (impl->matches.isEmpty())
    {
        return;
    }

    int previous = impl->currentMatch;
    if (previous < 0)
    {
        const int position = impl->viewer->textCursor().position();
        previous = impl->matches.size() - 1;
        for (int index = impl->matches.size() - 1; index >= 0; --index)
        {
            if (impl->matches.at(index).selectionEnd() <= position)
            {
                previous = index;
                break;
            }
        }
    }
    else
    {
        previous = (previous - 1 + impl->matches.size()) % impl->matches.size();
    }

    impl->selectMatch(previous);
}

void SuFindController::replaceCurrent()
{
    if (!impl->viewer || !impl->findBar || impl->viewer->isReadOnly())
    {
        return;
    }

    if (impl->matches.isEmpty())
    {
        updateMatches();
    }
    if (impl->matches.isEmpty())
    {
        return;
    }

    const QRegularExpression expression = impl->patternExpression();
    if (!expression.isValid())
    {
        // The pattern can have become invalid since the last refresh (for example the user
        // just typed an unmatched parenthesis); never replace against a stale match list.
        updateMatches();
        return;
    }

    // updateMatches() drops the index after every debounced document change, but the viewer
    // still shows the occurrence the user is about to replace. Prefer the selection over the
    // tracked index; otherwise the next click would skip that occurrence.
    const int selected = impl->matchAtSelection();
    if (selected >= 0)
    {
        impl->currentMatch = selected;
    }
    else if (impl->currentMatch < 0 || impl->currentMatch >= impl->matches.size())
    {
        findNext();
        return;
    }

    const QTextCursor match = impl->matches.at(impl->currentMatch);
    const QString replacement = impl->replacementFor(expression, match);
    QTextCursor replaced = match;
    replaced.insertText(replacement);
    // Matches that start inside the inserted text (for example when the replacement contains
    // the pattern) belong to the text just written, not to the next original occurrence.
    const int resume = replaced.position();

    updateMatches();
    int next = -1;
    for (int index = 0; index < impl->matches.size(); ++index)
    {
        if (impl->matches.at(index).selectionStart() >= resume)
        {
            next = index;
            break;
        }
    }
    impl->selectMatch(next >= 0 ? next : 0);
}

void SuFindController::replaceAll()
{
    if (!impl->viewer || !impl->findBar || impl->viewer->isReadOnly())
    {
        return;
    }

    updateMatches();
    if (impl->matches.isEmpty())
    {
        return;
    }

    const QRegularExpression expression = impl->patternExpression();
    const int count = impl->matches.size();
    QTextCursor documentCursor { impl->viewer->document() };
    documentCursor.beginEditBlock();
    for (int index = impl->matches.size() - 1; index >= 0; --index)
    {
        QTextCursor cursor = impl->matches.at(index);
        cursor.insertText(impl->replacementFor(expression, cursor));
    }
    documentCursor.endEditBlock();

    updateMatches();
    if (impl->findBar)
    {
        impl->findBar->setStatusText(tr("Replaced %1 occurrence(s)").arg(count));
    }
}

void SuFindController::updateMatches()
{
    if (!impl->findBar)
    {
        impl->matches.clear();
        impl->currentMatch = -1;
        return;
    }

    const QRegularExpression expression = impl->patternExpression();
    const bool patternValid = expression.isValid();
    impl->matches = patternValid ? impl->collectMatches(expression) : QList<QTextCursor> {};
    impl->currentMatch = -1;

    if (impl->findBar->findText().isEmpty())
    {
        impl->findBar->setStatusText({});
        return;
    }

    if (!patternValid)
    {
        impl->findBar->setStatusText(tr("Invalid regular expression"));
    }
    else if (impl->matches.isEmpty())
    {
        impl->findBar->setStatusText(tr("No results"));
    }
    else
    {
        impl->findBar->setStatusText(tr("%1 matches").arg(impl->matches.size()));
    }

    impl->findBar->updateButtonsState(!impl->matches.empty());
}

int SuFindController::matchCount() const
{
    return impl->matches.size();
}

int SuFindController::currentMatchIndex() const
{
    return impl->currentMatch;
}

// -----------------------------------------------------------------------------

SuFindControllerPrivate::SuFindControllerPrivate(SuTextViewer* theViewer, SuFindBar* theFindBar) :
    viewer { theViewer }, findBar { theFindBar }
{
}

QRegularExpression SuFindControllerPrivate::patternExpression() const
{
    if (!findBar)
    {
        return {};
    }

    const QString needle = findBar->findText();
    if (needle.isEmpty())
    {
        return {};
    }
    if (findBar->regex())
    {
        return QRegularExpression { needle };
    }
    return QRegularExpression { QRegularExpression::escape(needle) };
}

QString SuFindControllerPrivate::replacementFor(const QRegularExpression& expression, const QTextCursor& match) const
{
    if (!findBar)
    {
        return {};
    }

    const QString matched = match.selectedText();
    QString replacement = findBar->replacementText();
    if (findBar->regex() && expression.isValid())
    {
        // Re-match the block at the match position with the same case behavior to recover the
        // captures for $0/$1/... in the replacement. Matching the block instead of only the
        // selected text keeps lookahead/lookbehind and line anchors working.
        QRegularExpression matchExpression = expression;
        if (!findBar->caseSensitive())
        {
            matchExpression.setPatternOptions(matchExpression.patternOptions() |
                                              QRegularExpression::CaseInsensitiveOption);
        }
        const QTextBlock block = match.block();
        const int offset = match.selectionStart() - block.position();
        if (offset >= 0 && offset <= block.text().size())
        {
            const QRegularExpressionMatch regexMatch = matchExpression.match(block.text(), offset);
            if (regexMatch.hasMatch() && regexMatch.capturedStart() == offset &&
                regexMatch.capturedLength() == matched.size())
            {
                replacement = SuSearchResultApplier::expandReplacement(replacement, regexMatch.capturedTexts());
            }
        }
    }

    if (findBar->preserveCase())
    {
        replacement = applyPreservedCase(matched, replacement);
    }
    return replacement;
}

QList<QTextCursor> SuFindControllerPrivate::collectMatches(const QRegularExpression& expression) const
{
    QList<QTextCursor> matches;
    if (!viewer || !findBar || !expression.isValid())
    {
        return matches;
    }

    QTextDocument* document = viewer->document();
    if (!document)
    {
        return matches;
    }

    // QTextDocument::find() applies its own flags on top of the expression: without
    // FindCaseSensitively it matches case-insensitively even when the regex is case-sensitive,
    // so the bar's option has to travel in the flags.
    QTextDocument::FindFlags flags;
    if (findBar->caseSensitive())
    {
        flags |= QTextDocument::FindCaseSensitively;
    }

    QTextCursor cursor = document->find(expression, 0, flags);
    while (!cursor.isNull() && matches.size() < MaxFindMatches)
    {
        bool accepted = true;
        if (findBar->wholeWords())
        {
            const int start = cursor.selectionStart();
            const int end = cursor.selectionEnd();
            const bool leftOk = start <= 0 || !SuTextSearch::isWordCharacter(document->characterAt(start - 1));
            const bool rightOk =
                end >= document->characterCount() - 1 || !SuTextSearch::isWordCharacter(document->characterAt(end));
            accepted = leftOk && rightOk;
        }

        if (accepted)
        {
            matches.append(cursor);
        }

        const int from = cursor.selectionEnd();
        if (cursor.selectionStart() == from)
        {
            // A zero-length regex match (^, $, (?=...)) does not advance the search position;
            // move one character so the loop reaches the next one.
            if (from >= document->characterCount() - 1)
            {
                break;
            }
            cursor = document->find(expression, from + 1, flags);
        }
        else
        {
            cursor = document->find(expression, from, flags);
        }
    }

    return matches;
}

int SuFindControllerPrivate::matchAtSelection() const
{
    if (!viewer)
    {
        return -1;
    }

    const QTextCursor selection = viewer->textCursor();
    if (!selection.hasSelection())
    {
        return -1;
    }

    const int start = selection.selectionStart();
    const int end = selection.selectionEnd();
    for (int index = 0; index < matches.size(); ++index)
    {
        const QTextCursor& match = matches.at(index);
        if (match.selectionStart() == start && match.selectionEnd() == end)
        {
            return index;
        }
    }

    return -1;
}

void SuFindControllerPrivate::selectMatch(int index)
{
    if (index < 0 || index >= matches.size())
    {
        return;
    }

    currentMatch = index;
    viewer->setTextCursor(matches.at(index));
    findBar->setStatusText(SuFindController::tr("%1 of %2").arg(index + 1).arg(matches.size()));
}

void SuFindControllerPrivate::seedFromSelection()
{
    if (!viewer || !findBar)
    {
        return;
    }

    const QTextCursor cursor = viewer->textCursor();
    if (!cursor.hasSelection())
    {
        return;
    }

    const QString selected = cursor.selectedText();
    // A multi-line selection is not a find pattern; the length cap keeps a "select all" from
    // stuffing a whole document into a single-line field.
    if (!selected.contains(QChar::ParagraphSeparator) && selected.size() < 200)
    {
        findBar->setFindText(selected);
    }
}

QT_END_NAMESPACE
