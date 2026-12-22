// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"

#include <QWidget>

QT_BEGIN_NAMESPACE

class QMouseEvent;
class QProgressBar;
class QToolButton;

/**
 * @class SuProcessStatusWidget
 * @brief Compact always-visible status bar indicator for one family of active gusu processes.
 *
 * @details Two instances share the process registry: the language-server mode shows only
 * LanguageServer processes and no busy bar, while the other mode shows every remaining kind
 * and keeps the busy bar. Both instances stay visible when their list is empty. Clicking either
 * one (button or progress area) emits activated(); SuWindow uses that to reveal the Processes
 * view.
 */
class GUSU_EXPORT SuProcessStatusWidget : public QWidget
{
    Q_OBJECT
public:
    enum class Mode
    {
        OtherProcesses,
        LanguageServers
    };

    explicit SuProcessStatusWidget(QWidget* parent = nullptr);
    explicit SuProcessStatusWidget(Mode mode, QWidget* parent = nullptr);

signals:
    /// The user clicked the indicator; the Processes view should be revealed.
    void activated();

protected:
    void mousePressEvent(QMouseEvent* event) override;
    void changeEvent(QEvent* event) override;

private:
    void retranslateUi();
    void refresh();

    Mode mMode { Mode::OtherProcesses };
    QToolButton* mButton { nullptr };
    QProgressBar* mProgress { nullptr };
};

QT_END_NAMESPACE
