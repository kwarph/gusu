// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"

#include <QList>
#include <QWidget>

QT_BEGIN_NAMESPACE

class QListWidget;
class QPushButton;
class QScrollArea;
class QShowEvent;
class SuWindow;

/**
 * @class SuWelcomePage
 * @brief The shared-folder placeholder shown while no editor or view occupies the central area.
 *
 * @details The page is owned by the window's shared folder and installed with
 * QcwTabFolder::setPlaceholder(). It follows the compact layout of a modern welcome page: a
 * product header, the three product-neutral start commands (New Project, Open File and Find in
 * Files), recent files from the window's Open Recent Files list and help links. The product
 * profile supplies its summary through SuWindow; the page itself never names a language.
 */
class GUSU_EXPORT SuWelcomePage : public QWidget
{
    Q_OBJECT

public:
    explicit SuWelcomePage(SuWindow* window, QWidget* parent = nullptr);

    /// Rebuilds the page for a new UI language.
    void retranslateUi();

protected:
    void showEvent(QShowEvent* event) override;

private:
    void buildUi();
    void updateStartLinks();
    void rebuildRecentFiles();

    SuWindow* mWindow { nullptr };
    QScrollArea* mScrollArea { nullptr };
    QListWidget* mRecentList { nullptr };
    QList<QPushButton*> mStartButtons;
};

QT_END_NAMESPACE
