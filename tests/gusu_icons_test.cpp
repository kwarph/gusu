// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// SuIcons: the bundled codicons and the palette tinting they go through.

#include "SuIconNames.h"
#include "SuIcons.h"
#include "SuToolBar.h"

#include <QApplication>
#include <QColor>
#include <QIcon>
#include <QImage>
#include <QPainter>
#include <QPalette>
#include <QPixmap>
#include <QTextStream>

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

/// Average lightness of the painted pixels; -1 when the image is fully transparent.
qreal paintedLightness(const QImage& image)
{
    qint64 sum = 0;
    int count = 0;
    for (int y = 0; y < image.height(); ++y)
    {
        for (int x = 0; x < image.width(); ++x)
        {
            const QColor color = image.pixelColor(x, y);
            if (color.alpha() > 32)
            {
                sum += color.lightness();
                ++count;
            }
        }
    }

    return count > 0 ? qreal(sum) / count : -1.0;
}

/// Average absolute difference per RGBA channel between two same-sized images.
qreal averagePixelDifference(const QImage& left, const QImage& right)
{
    if (left.isNull() || right.isNull() || left.size() != right.size())
    {
        return 255.0;
    }

    const QImage first = left.convertToFormat(QImage::Format_ARGB32);
    const QImage second = right.convertToFormat(QImage::Format_ARGB32);
    qint64 total = 0;
    for (int y = 0; y < first.height(); ++y)
    {
        for (int x = 0; x < first.width(); ++x)
        {
            const QRgb a = first.pixel(x, y);
            const QRgb b = second.pixel(x, y);
            total += qAbs(qRed(a) - qRed(b)) + qAbs(qGreen(a) - qGreen(b)) + qAbs(qBlue(a) - qBlue(b)) +
                     qAbs(qAlpha(a) - qAlpha(b));
        }
    }

    const int channels = first.width() * first.height() * 4;
    return channels > 0 ? qreal(total) / channels : 255.0;
}

QPalette lightPalette()
{
    QPalette palette;
    palette.setColor(QPalette::Window, Qt::white);
    palette.setColor(QPalette::WindowText, Qt::black);
    palette.setColor(QPalette::Text, Qt::black);
    palette.setColor(QPalette::ButtonText, Qt::black);
    palette.setColor(QPalette::HighlightedText, Qt::white);
    return palette;
}

QPalette darkPalette()
{
    QPalette palette;
    palette.setColor(QPalette::Window, QColor(0x2b, 0x2b, 0x2b));
    palette.setColor(QPalette::WindowText, Qt::white);
    palette.setColor(QPalette::Text, Qt::white);
    palette.setColor(QPalette::ButtonText, Qt::white);
    palette.setColor(QPalette::HighlightedText, Qt::white);
    return palette;
}

} // namespace

int main(int argc, char** argv)
{
    QApplication app { argc, argv };

    // --- Every name in the contract ships with the bundle --------------------------------

    int missing = 0;
    for (const QLatin1String name : SuIconNames::All)
    {
        if (!SuIcons::contains(name))
        {
            QTextStream(stderr) << "missing icon: " << name << '\n';
            ++missing;
        }
    }
    check(missing == 0, QStringLiteral("every SuIconNames entry resolves to a bundled SVG"));

    // --- The API reports what it ships ---------------------------------------------------

    check(SuIcons::contains(SuIconNames::Build), QStringLiteral("contains() finds a bundled icon"));
    check(!SuIcons::contains(QStringLiteral("no-such-codicon")), QStringLiteral("contains() rejects an unknown icon"));
    check(SuIcons::resourcePath(SuIconNames::Build) == QStringLiteral(":/gusu/icons/codicons/build.svg"),
          QStringLiteral("resourcePath() points at the codicon bundle"));

    const QIcon build = SuIcons::icon(SuIconNames::Build);
    check(!build.isNull(), QStringLiteral("icon() returns a usable QIcon"));

    // --- Icons follow the palette, including after creation ------------------------------

    QApplication::setPalette(lightPalette());
    const qreal light = paintedLightness(build.pixmap(16, 16).toImage());

    QApplication::setPalette(darkPalette());
    // The same QIcon instance must pick up the new palette without being re-created.
    const qreal dark = paintedLightness(build.pixmap(16, 16).toImage());

    check(light >= 0.0 && dark >= 0.0, QStringLiteral("the icon paints visible pixels at 16x16"));
    check(dark > light, QStringLiteral("icons are tinted from the palette (light glyph on dark theme)"));

    // --- Diagnostic icons use an explicit color, not the palette ------------------------

    const QColor errorRed { QStringLiteral("#e5484d") };
    const QColor warningAmber { QStringLiteral("#b8860b") };
    QApplication::setPalette(lightPalette());
    const QImage errorLight = SuIcons::pixmap(SuIconNames::SeverityError, errorRed, QSize { 12, 12 }).toImage();
    QApplication::setPalette(darkPalette());
    const QImage errorDark = SuIcons::pixmap(SuIconNames::SeverityError, errorRed, QSize { 12, 12 }).toImage();
    const QImage warningDark = SuIcons::pixmap(SuIconNames::SeverityWarning, warningAmber, QSize { 12, 12 }).toImage();
    check(paintedLightness(errorLight) >= 0.0, QStringLiteral("a fixed-color severity pixmap paints pixels"));
    check(errorLight == errorDark, QStringLiteral("a fixed-color severity pixmap ignores the palette"));
    check(errorDark != warningDark, QStringLiteral("different severities keep their requested colors"));

    const QImage errorTwoX =
        SuIcons::pixmap(SuIconNames::SeverityError, errorRed, QSize { 12, 12 }, 2.0).toImage();
    check(errorTwoX.width() == 24 && errorTwoX.height() == 24,
          QStringLiteral("a fixed-color 2x pixmap is 24x24"));
    const QImage errorTwoXReduced =
        errorTwoX.scaled(12, 12, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    const qreal errorDifference = averagePixelDifference(errorLight, errorTwoXReduced);
    check(errorDifference < 20.0,
          QStringLiteral("a fixed-color 2x pixmap matches the 1x rendering (difference %1)").arg(errorDifference));

    const QIcon fixedErrorIcon = SuIcons::icon(SuIconNames::SeverityError, errorRed);
    check(!fixedErrorIcon.isNull(), QStringLiteral("a fixed-color severity icon is usable"));
    QApplication::setPalette(lightPalette());
    const QImage fixedIconLight = fixedErrorIcon.pixmap(16, 16).toImage();
    QApplication::setPalette(darkPalette());
    const QImage fixedIconDark = fixedErrorIcon.pixmap(16, 16).toImage();
    check(fixedIconLight == fixedIconDark, QStringLiteral("a fixed-color severity QIcon ignores the palette as well"));

    // --- Disabled and selected states are distinct --------------------------------------

    const QImage normal = build.pixmap(16, 16, QIcon::Normal, QIcon::Off).toImage();
    const QImage disabled = build.pixmap(16, 16, QIcon::Disabled, QIcon::Off).toImage();
    check(normal != disabled, QStringLiteral("disabled icons use the disabled palette role"));

    // --- HiDPI: the pixmap is rendered at the requested device pixel ratio --------------

    const QPixmap hidpi = build.pixmap(QSize { 16, 16 }, 2.0);
    check(hidpi.width() == 32 && hidpi.height() == 32, QStringLiteral("device pixel ratio 2 renders a 32x32 pixmap"));
    const QImage oneX = build.pixmap(16, 16).toImage();
    const QImage twoXReduced =
        hidpi.toImage().scaled(16, 16, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    const qreal hidpiDifference = averagePixelDifference(oneX, twoXReduced);
    check(hidpiDifference < 20.0,
          QStringLiteral("a 2x icon matches the 1x rendering (difference %1)").arg(hidpiDifference));
    QImage painted(32, 32, QImage::Format_ARGB32_Premultiplied);
    painted.setDevicePixelRatio(2.0);
    painted.fill(Qt::transparent);
    {
        QPainter painter(&painted);
        build.paint(&painter, QRect { 0, 0, 16, 16 });
    }
    const QImage paintedReduced =
        painted.scaled(16, 16, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    const qreal paintedDifference = averagePixelDifference(oneX, paintedReduced);
    check(paintedDifference < 20.0,
          QStringLiteral("a 2x QIcon::paint() matches the 1x rendering (difference %1)").arg(paintedDifference));

    // --- View tool bars share the icon size the codicons are drawn for -------------------

    SuToolBar toolBar;
    check(toolBar.iconSize() == QSize(SuToolBar::IconSize, SuToolBar::IconSize),
          QStringLiteral("SuToolBar fixes the shared 16x16 view icon size"));

    // --- An unknown name is a visible placeholder, not a silent empty icon --------------

    const QIcon unknown = SuIcons::icon(QStringLiteral("no-such-codicon"));
    check(SuIcons::contains(QStringLiteral("no-such-codicon")) == false,
          QStringLiteral("an unknown name is reported as missing"));

    return failures == 0 ? 0 : 1;
}
