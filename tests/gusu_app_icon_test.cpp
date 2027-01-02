// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// SuAppIcon: the product icon is the one application window icon, inherited by ordinary windows,
// dialogs and floating tab folders unless they explicitly choose another icon.

#include "SuAppIcon.h"
#include "SuProductInfo.h"

#include <QApplication>
#include <QDialog>
#include <QIcon>
#include <QPixmap>
#include <QTextStream>
#include <QWidget>

#include <QcwTabFolder.h>

namespace
{
int failures = 0;

void check(bool condition, const QString& message)
{
    QTextStream stream { condition ? stdout : stderr };
    stream << (condition ? "ok: " : "FAIL: ") << message << '\n';
    if (!condition)
    {
        ++failures;
    }
}

QIcon solidIcon(Qt::GlobalColor color)
{
    QPixmap pixmap { 16, 16 };
    pixmap.fill(color);
    return QIcon { pixmap };
}
} // namespace

int main(int argc, char** argv)
{
    QApplication app { argc, argv };
    QCoreApplication::setApplicationName(QStringLiteral("gusu-app-icon-test"));

    SuProduct::setInfo(SuProductInfo { QStringLiteral("test"), QStringLiteral("Test") });
    check(SuAppIcon::resourcePath() == QStringLiteral(":/gusu/icons/gusu.svg"),
          QStringLiteral("an unset product icon falls back to the bundled gusu icon"));
    check(!SuAppIcon::icon().isNull(), QStringLiteral("the fallback icon loads"));

    SuProduct::setInfo(SuProductInfo { QStringLiteral("test"), QStringLiteral("Test"),
                                       QStringLiteral(":/gusu/icons/codicons/gear.svg") });
    check(SuAppIcon::resourcePath() == QStringLiteral(":/gusu/icons/codicons/gear.svg"),
          QStringLiteral("the product icon resource is the configured one"));
    check(!SuAppIcon::icon().isNull(), QStringLiteral("the configured product icon loads"));

    SuAppIcon::applyToApplication();
    check(!QApplication::windowIcon().isNull(), QStringLiteral("the application window icon is set"));

    QWidget window;
    window.show();
    check(window.windowIcon().cacheKey() == QApplication::windowIcon().cacheKey(),
          QStringLiteral("a window without its own icon inherits the application icon"));

    QDialog dialog;
    dialog.show();
    check(dialog.windowIcon().cacheKey() == QApplication::windowIcon().cacheKey(),
          QStringLiteral("a dialog without its own icon inherits the application icon"));

    const QIcon firstTabIcon = solidIcon(Qt::red);
    QcwTabFolder floating;
    floating.setFloating(true);
    floating.addTab(new QWidget, QStringLiteral("First"), firstTabIcon);
    check(floating.windowIcon().cacheKey() == QApplication::windowIcon().cacheKey(),
          QStringLiteral("a floating folder keeps the application window icon"));
    check(floating.tabIcon(0).cacheKey() == firstTabIcon.cacheKey(),
          QStringLiteral("the tab keeps its own icon"));

    floating.addTab(new QWidget, QStringLiteral("Second"), solidIcon(Qt::blue));
    check(floating.windowIcon().cacheKey() == QApplication::windowIcon().cacheKey(),
          QStringLiteral("switching tabs in a floating folder keeps the application window icon"));

    return failures == 0 ? 0 : 1;
}
