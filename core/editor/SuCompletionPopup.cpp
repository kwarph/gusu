// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuCompletionPopup.h"

#include <QFontMetrics>
#include <QGuiApplication>
#include <QListView>
#include <QScreen>
#include <QStandardItem>
#include <QStandardItemModel>
#include <QVBoxLayout>

QT_BEGIN_NAMESPACE

SuCompletionPopup::SuCompletionPopup(QWidget* parent) :
    QFrame { parent, Qt::ToolTip | Qt::FramelessWindowHint | Qt::WindowDoesNotAcceptFocus }
{
    setFocusPolicy(Qt::NoFocus);
    setFrameShape(QFrame::NoFrame);
    // Showing a popup must never activate it or deactivate the editor's window: an activation
    // change sends FocusOut to the editor, which used to hide the popup in the same event-loop
    // turn. Both flags are needed on the platforms that honor only one of them.
    setAttribute(Qt::WA_ShowWithoutActivating);

    auto* layout = new QVBoxLayout { this };
    layout->setContentsMargins(1, 1, 1, 1);
    layout->setSpacing(0);

    mList = new QListView { this };
    mList->setFrameShape(QFrame::NoFrame);
    mList->setEditTriggers(QAbstractItemView::NoEditTriggers);
    mList->setSelectionMode(QAbstractItemView::SingleSelection);
    mList->setUniformItemSizes(true);
    mList->setFocusPolicy(Qt::NoFocus);

    mModel = new QStandardItemModel { this };
    mList->setModel(mModel);
    layout->addWidget(mList);

    connect(mList, &QListView::clicked, this, [this](const QModelIndex& index)
    {
        emit itemClicked(index.row());
    });

    hide();
}

SuCompletionPopup::~SuCompletionPopup() = default;

void SuCompletionPopup::setItems(const QList<QPair<QString, QString>>& items)
{
    // The popup may already be visible while the list narrows on every keystroke. Repainting
    // the intermediate empty model made the whole popup blink; keep updates off until showAt()
    // has the final rows and geometry.
    setUpdatesEnabled(false);
    mModel->clear();
    for (const auto& item : items)
    {
        const QString text = item.second.isEmpty() ? item.first : item.first + QStringLiteral("    ") + item.second;
        auto* row = new QStandardItem { text };
        row->setEditable(false);
        if (!item.second.isEmpty())
        {
            row->setToolTip(item.second);
        }
        mModel->appendRow(row);
    }

    if (mModel->rowCount() > 0)
    {
        mList->setCurrentIndex(mModel->index(0, 0));
    }
}

int SuCompletionPopup::count() const
{
    return mModel->rowCount();
}

int SuCompletionPopup::currentRow() const
{
    const QModelIndex index = mList->currentIndex();
    return index.isValid() ? index.row() : -1;
}

void SuCompletionPopup::moveSelection(int delta)
{
    if (mModel->rowCount() == 0)
    {
        return;
    }

    const int row = qBound(0, currentRow() + delta, mModel->rowCount() - 1);
    mList->setCurrentIndex(mModel->index(row, 0));
    mList->scrollTo(mList->currentIndex());
}

void SuCompletionPopup::showAt(const QPoint& globalPosition, int preferredWidth)
{
    if (mModel->rowCount() == 0)
    {
        setUpdatesEnabled(true);
        hide();
        return;
    }

    int width = preferredWidth;
    if (width <= 0)
    {
        int textWidth = 0;
        for (int row = 0; row < mModel->rowCount(); ++row)
        {
            textWidth = qMax(textWidth, fontMetrics().horizontalAdvance(mModel->item(row)->text()));
        }
        width = textWidth + 32;
    }
    width = qBound(220, width, 640);
    const int rows = qMin(mModel->rowCount(), 12);
    const int rowHeight = fontMetrics().height() + 6;
    const int height = rows * rowHeight + 4;

    resize(width, height);

    QPoint position = globalPosition;
    if (QScreen* screen = QGuiApplication::screenAt(globalPosition))
    {
        const QRect available = screen->availableGeometry();
        position.setX(qBound(available.left(), position.x(), available.right() - width));
        position.setY(qBound(available.top(), position.y(), available.bottom() - height));
    }

    move(position);
    setUpdatesEnabled(true);
    if (!isVisible())
    {
        show();
        raise();
    }
    else
    {
        update();
    }
}

QT_END_NAMESPACE
