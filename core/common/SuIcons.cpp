// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuIcons.h"

#include <QByteArray>
#include <QFile>
#include <QGlobalStatic>
#include <QGuiApplication>
#include <QHash>
#include <QIconEngine>
#include <QPainter>
#include <QPalette>
#include <QPen>
#include <QPixmap>
#include <QPixmapCache>
#include <QSvgRenderer>

#include <utility>

QT_BEGIN_NAMESPACE

namespace
{

// A pure WindowText stroke reads as harsh black on light palettes and harsh white on dark
// ones; pulling it this far towards the surface colour keeps icons visible without making
// them the loudest thing in a tree or on a tool bar. Mirrors qcw::themeIcon().
constexpr qreal kSurfaceBlend = 0.28;

constexpr char kIconPrefix[] = ":/gusu/icons/codicons/";

QString resourcePathFor(const QString& name)
{
    return QLatin1String(kIconPrefix) + name + QStringLiteral(".svg");
}

QByteArray loadSvg(const QString& name)
{
    QFile file(resourcePathFor(name));
    if (!file.open(QIODevice::ReadOnly))
    {
        return {};
    }

    return file.readAll();
}

/// A fixed-color pixmap for diagnostics: the same SVG tinted with an explicit color (alpha
/// included) instead of the palette. Cached per name/color/size/device ratio.
QPixmap fixedColorPixmap(const QString& name, const QColor& color, const QSize& size, qreal dpr)
{
    const QSize logicalSize = size.expandedTo(QSize(1, 1));
    const qreal scale = dpr > 0.0 ? dpr : 1.0;
    const int width = qMax(1, qRound(logicalSize.width() * scale));
    const int height = qMax(1, qRound(logicalSize.height() * scale));

    const QString cacheKey = QStringLiteral("gusu-codicon-color/%1/%2/%3x%4/%5")
                                 .arg(name)
                                 .arg(color.name(QColor::HexArgb))
                                 .arg(width)
                                 .arg(height)
                                 .arg(qRound(scale * 1000));

    QPixmap pixmap;
    if (QPixmapCache::find(cacheKey, &pixmap))
    {
        return pixmap;
    }

    pixmap = QPixmap(width, height);
    pixmap.fill(Qt::transparent);
    pixmap.setDevicePixelRatio(scale);

    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing, true);

    QByteArray svg = loadSvg(name);
    if (!svg.isEmpty())
    {
        svg.replace("currentColor", color.name(QColor::HexRgb).toLatin1());
    }

    painter.setOpacity(color.alphaF());

    QSvgRenderer renderer(svg);
    if (renderer.isValid())
    {
        renderer.render(&painter, QRectF(0, 0, logicalSize.width(), logicalSize.height()));
    }
    else
    {
        // Keep a visible placeholder instead of silently returning an empty pixmap.
        const QRectF box { 3.0, 3.0, logicalSize.width() - 6.0, logicalSize.height() - 6.0 };
        painter.setPen(QPen(color, 1.5));
        painter.drawRect(box);
    }

    painter.end();
    QPixmapCache::insert(cacheKey, pixmap);
    return pixmap;
}

QColor iconColor(const QPalette& palette, QIcon::Mode mode)
{
    QColor color;

    switch (mode)
    {
    case QIcon::Disabled:
        color = palette.color(QPalette::Disabled, QPalette::WindowText);
        break;
    case QIcon::Selected:
        color = palette.color(QPalette::Active, QPalette::HighlightedText);
        break;
    case QIcon::Active:
    case QIcon::Normal:
        color = palette.color(QPalette::Active, QPalette::WindowText);
        break;
    }

    // A custom theme may omit a role; never fall back to black, which would disappear on a
    // dark palette.
    if (!color.isValid())
    {
        color = palette.color(QPalette::Active, QPalette::Text);
    }
    if (!color.isValid())
    {
        color = palette.color(QPalette::Active, QPalette::ButtonText);
    }

    if ((mode == QIcon::Normal || mode == QIcon::Active) && color.isValid())
    {
        const QColor surface = palette.color(QPalette::Active, QPalette::Window);
        if (surface.isValid())
        {
            color = QColor(qRound(color.red() + (surface.red() - color.red()) * kSurfaceBlend),
                           qRound(color.green() + (surface.green() - color.green()) * kSurfaceBlend),
                           qRound(color.blue() + (surface.blue() - color.blue()) * kSurfaceBlend), color.alpha());
        }
    }

    return color;
}

class CodiconEngine final : public QIconEngine
{
public:
    explicit CodiconEngine(QString name) :
        CodiconEngine(name, loadSvg(name), true)
    {
    }

    void paint(QPainter* painter, const QRect& rect, QIcon::Mode mode, QIcon::State state) override
    {
        const qreal dpr = painter->device() ? painter->device()->devicePixelRatioF() : 1.0;
        painter->drawPixmap(rect, scaledPixmap(rect.size(), mode, state, dpr));
    }

    QPixmap pixmap(const QSize& size, QIcon::Mode mode, QIcon::State state) override
    {
        return scaledPixmap(size, mode, state, 1.0);
    }

    QPixmap scaledPixmap(const QSize& size, QIcon::Mode mode, QIcon::State state, qreal scale) override
    {
        const QSize logicalSize = size.expandedTo(QSize(1, 1));
        return renderPixmap(logicalSize, scale > 0.0 ? scale : 1.0, mode, state);
    }

    QSize actualSize(const QSize& size, QIcon::Mode mode, QIcon::State state) override
    {
        Q_UNUSED(mode);
        Q_UNUSED(state);
        return size.expandedTo(QSize(1, 1));
    }

    QList<QSize> availableSizes(QIcon::Mode mode, QIcon::State state) override
    {
        Q_UNUSED(mode);
        Q_UNUSED(state);
        return { QSize(16, 16), QSize(22, 22), QSize(32, 32), QSize(48, 48) };
    }

    QIconEngine* clone() const override
    {
        return new CodiconEngine(mName, mSvg, false);
    }

    QString key() const override
    {
        return QStringLiteral("gusu-codicon:") + mName;
    }

    bool isNull() override
    {
        return !mValid;
    }

private:
    CodiconEngine(QString name, QByteArray svg, bool warnOnFailure) :
        mName(std::move(name)), mSvg(std::move(svg))
    {
        QSvgRenderer probe(mSvg);
        mValid = probe.isValid();
        if (!mValid && warnOnFailure)
        {
            qWarning("SuIcons: cannot load icon '%s' (expected %s)", qUtf8Printable(mName),
                     qUtf8Printable(resourcePathFor(mName)));
        }
    }

    QPixmap renderPixmap(const QSize& size, qreal dpr, QIcon::Mode mode, QIcon::State state) const
    {
        Q_UNUSED(state);
        const QColor color = iconColor(QGuiApplication::palette(), mode);
        const int width = qMax(1, qRound(size.width() * dpr));
        const int height = qMax(1, qRound(size.height() * dpr));

        const QString cacheKey = QStringLiteral("gusu-codicon/%1/%2/%3x%4/%5/%6")
                                     .arg(mName)
                                     .arg(color.name(QColor::HexRgb))
                                     .arg(width)
                                     .arg(height)
                                     .arg(qRound(dpr * 1000))
                                     .arg(static_cast<int>(mode));

        QPixmap pixmap;
        if (QPixmapCache::find(cacheKey, &pixmap))
        {
            return pixmap;
        }

        pixmap = QPixmap(width, height);
        pixmap.fill(Qt::transparent);
        pixmap.setDevicePixelRatio(dpr);

        QPainter painter(&pixmap);
        painter.setRenderHint(QPainter::Antialiasing, true);

        if (mValid)
        {
            QByteArray svg = mSvg;
            svg.replace("currentColor", color.name(QColor::HexRgb).toLatin1());

            QSvgRenderer renderer(svg);
            renderer.render(&painter, QRectF(0, 0, size.width(), size.height()));
        }
        else
        {
            // Keep a visible placeholder instead of silently returning an empty icon.
            const QRectF box { 3.0, 3.0, size.width() - 6.0, size.height() - 6.0 };
            painter.setPen(QPen(color, 1.5));
            painter.drawRect(box);
        }

        painter.end();
        QPixmapCache::insert(cacheKey, pixmap);
        return pixmap;
    }

    QString mName;
    QByteArray mSvg;
    bool mValid = false;
};

class FixedColorCodiconEngine final : public QIconEngine
{
public:
    FixedColorCodiconEngine(QString name, QColor color) :
        mName(std::move(name)), mColor(std::move(color)), mValid { SuIcons::contains(mName) }
    {
        if (!mValid)
        {
            qWarning("SuIcons: cannot load icon '%s' (expected %s)", qUtf8Printable(mName),
                     qUtf8Printable(resourcePathFor(mName)));
        }
    }

    void paint(QPainter* painter, const QRect& rect, QIcon::Mode mode, QIcon::State state) override
    {
        Q_UNUSED(mode);
        Q_UNUSED(state);
        const qreal dpr = painter->device() ? painter->device()->devicePixelRatioF() : 1.0;
        painter->drawPixmap(rect, scaledPixmap(rect.size(), mode, state, dpr));
    }

    QPixmap pixmap(const QSize& size, QIcon::Mode mode, QIcon::State state) override
    {
        Q_UNUSED(mode);
        Q_UNUSED(state);
        return fixedColorPixmap(mName, mColor, size, 1.0);
    }

    QPixmap scaledPixmap(const QSize& size, QIcon::Mode mode, QIcon::State state, qreal scale) override
    {
        Q_UNUSED(mode);
        Q_UNUSED(state);
        return fixedColorPixmap(mName, mColor, size, scale > 0.0 ? scale : 1.0);
    }

    QSize actualSize(const QSize& size, QIcon::Mode mode, QIcon::State state) override
    {
        Q_UNUSED(mode);
        Q_UNUSED(state);
        return size.expandedTo(QSize(1, 1));
    }

    QList<QSize> availableSizes(QIcon::Mode mode, QIcon::State state) override
    {
        Q_UNUSED(mode);
        Q_UNUSED(state);
        return { QSize(16, 16), QSize(22, 22), QSize(32, 32), QSize(48, 48) };
    }

    QIconEngine* clone() const override
    {
        return new FixedColorCodiconEngine(*this);
    }

    QString key() const override
    {
        return QStringLiteral("gusu-codicon-color:") + mName + QLatin1Char { ':' } + mColor.name(QColor::HexArgb);
    }

    bool isNull() override
    {
        return !mValid;
    }

private:
    QString mName;
    QColor mColor;
    bool mValid { false };
};

class FixedColorCodiconCache
{
public:
    QIcon icon(const QString& name, const QColor& color)
    {
        const QString key = name + QLatin1Char { '|' } + color.name(QColor::HexArgb);
        auto it = mIcons.find(key);
        if (it == mIcons.end())
        {
            it = mIcons.insert(key, QIcon(new FixedColorCodiconEngine(name, color)));
        }

        return it.value();
    }

private:
    QHash<QString, QIcon> mIcons;
};

Q_GLOBAL_STATIC(FixedColorCodiconCache, fixedColorCodiconCache)

class CodiconCache
{
public:
    QIcon icon(const QString& name)
    {
        auto it = mIcons.find(name);
        if (it == mIcons.end())
        {
            it = mIcons.insert(name, QIcon(new CodiconEngine(name)));
        }

        return it.value();
    }

private:
    QHash<QString, QIcon> mIcons;
};

Q_GLOBAL_STATIC(CodiconCache, codiconCache)

} // namespace

QIcon SuIcons::icon(const QString& name)
{
    if (name.isEmpty())
    {
        return {};
    }

    return codiconCache->icon(name);
}

QPixmap SuIcons::pixmap(const QString& name, const QColor& color, const QSize& size, qreal devicePixelRatio)
{
    if (name.isEmpty() || !color.isValid())
    {
        return {};
    }

    return fixedColorPixmap(name, color, size, devicePixelRatio);
}

QIcon SuIcons::icon(const QString& name, const QColor& color)
{
    if (name.isEmpty() || !color.isValid())
    {
        return {};
    }

    return fixedColorCodiconCache->icon(name, color);
}

bool SuIcons::contains(const QString& name)
{
    return !name.isEmpty() && QFile::exists(resourcePathFor(name));
}

QString SuIcons::resourcePath(const QString& name)
{
    return resourcePathFor(name);
}

QT_END_NAMESPACE
