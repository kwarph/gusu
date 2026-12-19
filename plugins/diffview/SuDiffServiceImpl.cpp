// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuDiffServiceImpl.h"

#include "SuDiffFiles.h"
#include "SuDiffModel.h"
#include "SuDiffView.h"
#include "SuDiffViewTypes.h"
#include "SuIconNames.h"
#include "SuIcons.h"

#include <QApplication>
#include <QCoreApplication>
#include <QIcon>

#include <QcwNotification.h>
#include <QcwNotificationManager.h>
#include <QcwPluginManager.h>
#include <QcwTabFolder.h>
#include <QcwView.h>
#include <QcwViewCreator.h>
#include <QcwWindow.h>

QT_BEGIN_NAMESPACE

namespace
{
QString translate(const char* text)
{
    return QCoreApplication::translate("SuDiffServiceImpl", text);
}

void postWarning(const QString& text)
{
    QcwNotification notification;
    notification.level = QcwNotification::Level::Warning;
    notification.title = translate("Compare Files");
    notification.text = text;
    notificationManager->post(notification);
}

QcwWindow* windowForOrigin(QWidget* origin)
{
    if (auto* view = qobject_cast<QcwView*>(origin))
    {
        if (auto* window = view->owningWindow())
        {
            return window;
        }
    }
    if (origin)
    {
        if (auto* window = qobject_cast<QcwWindow*>(origin->window()))
        {
            return window;
        }
    }
    return qobject_cast<QcwWindow*>(QApplication::activeWindow());
}

bool resolveSide(const SuDiffSide& side, QString* text, QString* error)
{
    if (!side.text.isEmpty() || side.path.isEmpty())
    {
        *text = side.text;
        return true;
    }
    if (side.binary)
    {
        *error = translate("Binary files cannot be compared.");
        return false;
    }
    return readSuDiffFile(side.path, text, error);
}
} // namespace

QString SuDiffServiceImpl::serviceName() const
{
    return QStringLiteral("Diff");
}

bool SuDiffServiceImpl::showDiff(QWidget* origin, const SuDiffSide& left, const SuDiffSide& right, const QString& title)
{
    QcwWindow* window = windowForOrigin(origin);
    if (!window)
    {
        postWarning(translate("The requesting widget belongs to no window."));
        return false;
    }
    QcwTabFolder* folder = window->sharedFolder();
    if (!folder)
    {
        postWarning(translate("The window has no editor area for the diff."));
        return false;
    }

    QString leftText;
    QString rightText;
    QString error;
    if (!resolveSide(left, &leftText, &error))
    {
        postWarning(error);
        return false;
    }
    if (!resolveSide(right, &rightText, &error))
    {
        postWarning(error);
        return false;
    }

    auto* creator = pluginManager->getPluginT<QcwViewCreator>(QString(SuDiffViewTypes::DiffView));
    if (!creator)
    {
        postWarning(translate("The diff view is not available."));
        return false;
    }

    const QList<QVariant> args { left.path, right.path, left.label, right.label };
    auto* view = qobject_cast<SuDiffView*>(creator->create(nullptr, true, args));
    if (!view || !view->model())
    {
        delete view;
        postWarning(translate("The diff view could not be created."));
        return false;
    }

    view->model()->setTexts(leftText, rightText, left.label, right.label);
    view->setSideLabels(left.label, right.label);

    QString tabTitle = title;
    if (tabTitle.isEmpty())
    {
        const QString leftName = left.label.isEmpty() ? translate("Left") : left.label;
        const QString rightName = right.label.isEmpty() ? translate("Right") : right.label;
        tabTitle = translate("Compare %1 and %2").arg(leftName, rightName);
    }
    tabTitle = QcwWindow::makeNewViewName(window, tabTitle);
    view->setWindowTitle(tabTitle);
    const int index = folder->addTab(view, tabTitle, SuIcons::icon(SuIconNames::Diff));
    folder->setCurrentIndex(index);
    window->revealView(view);
    return true;
}

QT_END_NAMESPACE
