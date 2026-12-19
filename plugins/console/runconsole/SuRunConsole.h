// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuConsole.h"

QT_BEGIN_NAMESPACE

class QFrame;
class QLineEdit;
class QShowEvent;
class QWidget;

/**
 * @class SuRunConsole
 * @brief One output page of the Run host, wired by the host to one run id.
 *
 * @details The page is a SuConsole without its own top-right toolbar: the host owns Stop,
 * Clear and page closing, and the inner console keeps only the text surface and the find bar.
 * A bottom input row (shown only while a normal run is active) sends one line to the child's
 * stdin; the host forwards inputSubmitted() to SuRunService::writeInput(). Debug pages leave
 * the row hidden because their stdin belongs to the DAP adapter.
 */
class SuRunConsole : public SuConsole
{
    Q_OBJECT
public:
    explicit SuRunConsole(QWidget* parent = nullptr);

    /// Shows or hides the input row. Disabling it clears the pending text.
    void setInputEnabled(bool enabled);
    bool isInputEnabled() const;

signals:
    /// One entered line, without the trailing newline. Empty means the user pressed Enter on
    /// an empty field; the host sends the newline anyway.
    void inputSubmitted(const QString& text);

protected:
    void postSetupUi() override;
    void showEvent(QShowEvent* event) override;

private:
    void submitInput();
    void focusInput();

    QFrame* mSeparator { nullptr };
    QWidget* mInputRow { nullptr };
    QLineEdit* mInput { nullptr };
};

QT_END_NAMESPACE
