// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"

#include <QFrame>
#include <QList>
#include <QPair>
#include <QString>

QT_BEGIN_NAMESPACE

class QListView;
class QStandardItemModel;

/**
 * @class SuCompletionPopup
 * @brief The focusless list of completion candidates shown next to the cursor.
 *
 * @details The popup is a tool window: it never takes focus, so the editor keeps receiving the
 * keystrokes and the language support drives Up/Down/Enter/Esc through the viewer's event
 * filter. It knows nothing about LSP or files; the caller supplies a label and a detail for
 * each row.
 */
class GUSU_EXPORT SuCompletionPopup : public QFrame
{
    Q_OBJECT
public:
    explicit SuCompletionPopup(QWidget* parent = nullptr);
    ~SuCompletionPopup() override;

    /// Replaces the rows and selects the first one.
    void setItems(const QList<QPair<QString, QString>>& items);

    int count() const;
    int currentRow() const;

    /// Moves the current row by @p delta, clamped to the list.
    void moveSelection(int delta);

    /// Shows the popup at a global position, adjusted to stay on the screen.
    void showAt(const QPoint& globalPosition, int preferredWidth);

signals:
    void itemClicked(int row);

private:
    QListView* mList { nullptr };
    QStandardItemModel* mModel { nullptr };
};

QT_END_NAMESPACE
