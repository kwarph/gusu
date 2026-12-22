// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"

#include <QWidget>

QT_BEGIN_NAMESPACE

class SuFindBarPrivate;

/**
 * @class SuFindBar
 * @brief The find/replace strip a text view puts above its viewer.
 *
 * @details The bar owns no search state beyond its fields: SuFindController performs the
 * matching against the document and drives next/previous; a read-only consumer such as
 * SuConsole only ever calls showFind(). Enter and Shift+Enter in either text field map to next
 * and previous, Escape closes the strip and emits closeRequested().
 */
class GUSU_EXPORT SuFindBar : public QWidget
{
    Q_OBJECT
public:
    explicit SuFindBar(QWidget* parent = nullptr);
    ~SuFindBar() override;

    void showFind();
    void showReplace();
    void focusFind();
    void setFindText(const QString& text);
    void setReplacementText(const QString& text);

    QString findText() const;
    QString replacementText() const;
    bool caseSensitive() const;
    bool wholeWords() const;
    bool regex() const;
    bool preserveCase() const;

    /// Programmatic switches, for tests and for restoring a settings value.
    void setCaseSensitive(bool sensitive);
    void setWholeWords(bool wholeWords);
    void setRegex(bool regex);
    void setPreserveCase(bool preserve);

    /// A short result line, for example the match count after the controller recomputed it.
    void setStatusText(const QString& text);
    QString statusText() const;

    /// Shows or hides the replace row's toggle. A read-only viewer hides it, so a console
    /// never offers a replace action the controller would refuse.
    void setReplaceEnabled(bool enabled);

    void updateButtonsState(bool hasMatches);

signals:
    void findNextRequested();
    void findPreviousRequested();
    void replaceCurrentRequested();
    void replaceAllRequested();
    void patternChanged();
    void closeRequested();

protected:
    void showEvent(QShowEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void changeEvent(QEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void retranslateUi();

    SuFindBarPrivate* impl;
};

QT_END_NAMESPACE
