// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuHtmlContainer.h"

#include <QApplication>
#include <QBrush>
#include <QColor>
#include <QConicalGradient>
#include <QFileInfo>
#include <QFontDatabase>
#include <QFontInfo>
#include <QFontMetrics>
#include <QGuiApplication>
#include <QImageReader>
#include <QLinearGradient>
#include <QLocale>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QPolygonF>
#include <QRadialGradient>
#include <QScreen>
#include <QStringList>

#include <algorithm>
#include <cmath>

namespace
{
constexpr float kUnboundedClip = 1.0e6f;

QPainter* toPainter(litehtml::uint_ptr hdc)
{
    return reinterpret_cast<QPainter*>(hdc);
}

QFont* toFont(litehtml::uint_ptr hFont)
{
    return reinterpret_cast<QFont*>(hFont);
}

QRectF toRectF(const litehtml::position& pos)
{
    return { static_cast<float>(pos.x), static_cast<float>(pos.y), static_cast<float>(pos.width),
             static_cast<float>(pos.height) };
}

QColor toColor(const litehtml::web_color& color)
{
    return { color.red, color.green, color.blue, color.alpha };
}

QPainterPath roundedPath(const QRectF& rect, const litehtml::border_radiuses& radius)
{
    const qreal rx = std::max({ static_cast<float>(radius.top_left_x), static_cast<float>(radius.top_right_x),
                                static_cast<float>(radius.bottom_right_x), static_cast<float>(radius.bottom_left_x) });
    const qreal ry = std::max({ static_cast<float>(radius.top_left_y), static_cast<float>(radius.top_right_y),
                                static_cast<float>(radius.bottom_right_y), static_cast<float>(radius.bottom_left_y) });
    QPainterPath path;
    if (rx > 0 || ry > 0)
    {
        path.addRoundedRect(rect, rx, ry, Qt::AbsoluteSize);
    }
    else
    {
        path.addRect(rect);
    }
    return path;
}

// litehtml gives every draw callback a non-owning chain of clipping regions in the same coordinate
// space as the positions passed to the callback. Intersect all of them with the painter's clip.
void applyClipping(QPainter* painter, const litehtml::clipping* clip)
{
    if (!painter || !clip)
    {
        return;
    }
    litehtml::clipping::apply(clip, [painter](const litehtml::clipping& region)
    {
        const QRectF rect = toRectF(region.pos());
        if (region.clips_x() && region.clips_y())
        {
            const litehtml::border_radiuses& radius = region.radius();
            const bool rounded = radius.top_left_x.value() != 0.0f || radius.top_left_y.value() != 0.0f ||
                                 radius.top_right_x.value() != 0.0f || radius.top_right_y.value() != 0.0f ||
                                 radius.bottom_right_x.value() != 0.0f || radius.bottom_right_y.value() != 0.0f ||
                                 radius.bottom_left_x.value() != 0.0f || radius.bottom_left_y.value() != 0.0f;
            if (rounded)
            {
                painter->setClipPath(roundedPath(rect, radius), Qt::IntersectClip);
            }
            else
            {
                painter->setClipRect(rect, Qt::IntersectClip);
            }
        }
        else if (region.clips_x())
        {
            painter->setClipRect(QRectF { rect.x(), -kUnboundedClip, rect.width(), 2 * kUnboundedClip },
                                 Qt::IntersectClip);
        }
        else if (region.clips_y())
        {
            painter->setClipRect(QRectF { -kUnboundedClip, rect.y(), 2 * kUnboundedClip, rect.height() },
                                 Qt::IntersectClip);
        }
    });
}

// A background layer paints only inside its border box (rounded) and its clip box.
void applyLayerClip(QPainter* painter, const litehtml::background_layer& layer)
{
    const QRectF borderBox = toRectF(layer.border_box);
    painter->setClipPath(roundedPath(borderBox, layer.border_radius), Qt::IntersectClip);
    if (layer.clip_box.width.value() > 0.0f || layer.clip_box.height.value() > 0.0f)
    {
        painter->setClipRect(toRectF(layer.clip_box), Qt::IntersectClip);
    }
}

bool hasRadius(const litehtml::border_radiuses& radius)
{
    return radius.top_left_x.value() != 0.0f || radius.top_left_y.value() != 0.0f ||
           radius.top_right_x.value() != 0.0f || radius.top_right_y.value() != 0.0f ||
           radius.bottom_right_x.value() != 0.0f || radius.bottom_right_y.value() != 0.0f ||
           radius.bottom_left_x.value() != 0.0f || radius.bottom_left_y.value() != 0.0f;
}

QColor resolveColor(const litehtml::web_color& color)
{
    return toColor(color);
}

bool isVisibleBorder(const litehtml::border& border)
{
    return border.width.value() > 0.0f && border.style > litehtml::border_style_hidden;
}

Qt::PenStyle penStyle(litehtml::border_style style)
{
    switch (style)
    {
    case litehtml::border_style_dotted:
        return Qt::DotLine;
    case litehtml::border_style_dashed:
        return Qt::DashLine;
    default:
        return Qt::SolidLine;
    }
}

QStringList fontFamilies(const std::string& family, QFont::StyleHint& styleHint, const QFont& defaultFont)
{
    QStringList families;
    const QStringList tokens = QString::fromStdString(family).split(',', Qt::SkipEmptyParts);
    for (const QString& token : tokens)
    {
        QString name = token.trimmed();
        if (name.size() >= 2 && name.startsWith('"') && name.endsWith('"'))
        {
            name = name.mid(1, name.size() - 2);
        }
        else if (name.size() >= 2 && name.startsWith('\'') && name.endsWith('\''))
        {
            name = name.mid(1, name.size() - 2);
        }
        if (name.isEmpty())
        {
            continue;
        }
        const QString lower = name.toLower();
        if (lower == QLatin1String("monospace"))
        {
            styleHint = QFont::TypeWriter;
            families += QFontDatabase::systemFont(QFontDatabase::FixedFont).families();
        }
        else if (lower == QLatin1String("serif"))
        {
            styleHint = QFont::Serif;
        }
        else if (lower == QLatin1String("sans-serif"))
        {
            styleHint = QFont::SansSerif;
        }
        else if (lower == QLatin1String("system-ui") || lower == QLatin1String("cursive") ||
                 lower == QLatin1String("fantasy"))
        {
            families += defaultFont.families();
        }
        else
        {
            families.append(name);
        }
    }
    if (families.isEmpty())
    {
        families = defaultFont.families();
    }
    return families;
}

Qt::CursorShape cursorShapeFor(const QString& name)
{
    const QString cursor = name.trimmed().toLower();
    if (cursor == QLatin1String("pointer") || cursor == QLatin1String("hand") || cursor == QLatin1String("grab"))
    {
        return Qt::PointingHandCursor;
    }
    if (cursor == QLatin1String("text") || cursor == QLatin1String("vertical-text"))
    {
        return Qt::IBeamCursor;
    }
    if (cursor == QLatin1String("wait"))
    {
        return Qt::WaitCursor;
    }
    if (cursor == QLatin1String("progress"))
    {
        return Qt::BusyCursor;
    }
    if (cursor == QLatin1String("move"))
    {
        return Qt::SizeAllCursor;
    }
    if (cursor == QLatin1String("crosshair"))
    {
        return Qt::CrossCursor;
    }
    if (cursor == QLatin1String("not-allowed") || cursor == QLatin1String("no-drop"))
    {
        return Qt::ForbiddenCursor;
    }
    return Qt::ArrowCursor;
}

void addColorStops(QGradient& gradient, const std::vector<litehtml::background_layer::color_point>& points)
{
    for (const auto& point : points)
    {
        if (point.offset <= 0)
        {
            gradient.setColorAt(0.0, toColor(point.color));
        }
        else if (point.offset >= 1)
        {
            gradient.setColorAt(1.0, toColor(point.color));
        }
        else
        {
            gradient.setColorAt(point.offset, toColor(point.color));
        }
    }
}
} // namespace

SuHtmlContainer::SuHtmlContainer()
{
    setDefaultFont(QApplication::font());
}

SuHtmlContainer::~SuHtmlContainer() = default;

void SuHtmlContainer::setBaseUrl(const QUrl& url)
{
    mBaseUrl = url;
}

QUrl SuHtmlContainer::baseUrl() const
{
    return mBaseUrl;
}

void SuHtmlContainer::setDefaultFont(const QFont& font)
{
    mDefaultFont = font;
    const QFontInfo info { mDefaultFont };
    QString family = info.family();
    if (family.isEmpty())
    {
        family = QApplication::font().family();
    }
    mDefaultFontFamily = family.toUtf8();
}

QFont SuHtmlContainer::defaultFont() const
{
    return mDefaultFont;
}

void SuHtmlContainer::setViewport(int x, int y, int width, int height)
{
    mViewportX = x;
    mViewportY = y;
    mViewportWidth = std::max(1, width);
    mViewportHeight = std::max(1, height);
}

void SuHtmlContainer::clearImages()
{
    mImageIds.clear();
    mImages.clear();
    mNextImageId = 1;
}

void SuHtmlContainer::setRepaintCallback(std::function<void(const QRect&)> callback)
{
    mRepaintCallback = std::move(callback);
}

void SuHtmlContainer::setLinkClickedCallback(std::function<void(const QUrl&)> callback)
{
    mLinkClickedCallback = std::move(callback);
}

void SuHtmlContainer::setCursorCallback(std::function<void(Qt::CursorShape)> callback)
{
    mCursorCallback = std::move(callback);
}

void SuHtmlContainer::setCaptionCallback(std::function<void(const QString&)> callback)
{
    mCaptionCallback = std::move(callback);
}

void SuHtmlContainer::setImageClickedCallback(std::function<void(const QUrl&)> callback)
{
    mImageClickedCallback = std::move(callback);
}

void SuHtmlContainer::setClickModifiers(bool ctrl)
{
    mCtrlClick = ctrl;
}

litehtml::uint_ptr SuHtmlContainer::create_font(const litehtml::font_description& descr,
                                                const litehtml::document* /*doc*/,
                                                litehtml::font_metrics* fm)
{
    QFont::StyleHint styleHint = QFont::AnyStyle;
    QFont font = mDefaultFont;
    const QStringList families = fontFamilies(descr.family, styleHint, mDefaultFont);
    font.setFamilies(families);
    if (styleHint != QFont::AnyStyle)
    {
        font.setStyleHint(styleHint);
    }
    const int pixelSize = std::max(1, static_cast<int>(std::lround(static_cast<float>(descr.size))));
    font.setPixelSize(pixelSize);
    font.setWeight(static_cast<QFont::Weight>(std::clamp(descr.weight, 100, 900)));
    font.setStyle(descr.style == litehtml::font_style_italic ? QFont::StyleItalic : QFont::StyleNormal);
    if (descr.decoration_line & litehtml::text_decoration_line_underline)
    {
        font.setUnderline(true);
    }
    if (descr.decoration_line & litehtml::text_decoration_line_overline)
    {
        font.setOverline(true);
    }
    if (descr.decoration_line & litehtml::text_decoration_line_line_through)
    {
        font.setStrikeOut(true);
    }

    if (fm)
    {
        const QFontMetrics metrics { font };
        fm->font_size = descr.size;
        fm->height = metrics.height();
        fm->ascent = metrics.ascent();
        fm->descent = metrics.descent();
        fm->x_height = metrics.xHeight();
        fm->ch_width = metrics.horizontalAdvance(QLatin1Char { '0' });
        fm->line_height = metrics.height();
        fm->draw_spaces = true;
        fm->sub_shift = descr.size / 5;
        fm->super_shift = descr.size / 3;
    }
    return reinterpret_cast<litehtml::uint_ptr>(new QFont { font });
}

void SuHtmlContainer::delete_font(litehtml::uint_ptr hFont)
{
    delete toFont(hFont);
}

litehtml::pixel_t SuHtmlContainer::text_width(const char* text, litehtml::uint_ptr hFont)
{
    const QFont* font = toFont(hFont);
    if (!font || !text)
    {
        return 0;
    }
    return { static_cast<float>(QFontMetrics(*font).horizontalAdvance(QString::fromUtf8(text))) };
}

void SuHtmlContainer::draw_text(litehtml::uint_ptr hdc, const char* text, const litehtml::draw_text_opt& opt)
{
    QPainter* painter = toPainter(hdc);
    const QFont* font = toFont(opt.font);
    if (!painter || !font || !text)
    {
        return;
    }
    painter->save();
    applyClipping(painter, opt.clip);
    painter->setFont(*font);
    painter->setPen(resolveColor(opt.color));
    // QPainter's rectangle-aligned drawText takes the baseline from the shaped run. When a Latin
    // run contains a fallback glyph (CJK punctuation in mixed text), the fallback font's ascent
    // moves that baseline down; the placement rectangle litehtml gives us only fits the primary
    // font and then clips the descenders. litehtml laid the line out with the primary font
    // metrics, so draw at that baseline and let fallback glyphs paint outside the line box.
    const QFontMetrics metrics { *font };
    painter->drawText(QPointF { static_cast<float>(opt.pos.x),
                                static_cast<float>(opt.pos.y) + metrics.ascent() },
                      QString::fromUtf8(text));
    painter->restore();
}

litehtml::pixel_t SuHtmlContainer::pt_to_px(float pt) const
{
    const QScreen* screen = QGuiApplication::primaryScreen();
    const float dpi = screen ? static_cast<float>(screen->logicalDotsPerInch()) : 96.0f;
    return { pt * dpi / 72.0f };
}

litehtml::pixel_t SuHtmlContainer::get_default_font_size() const
{
    return { QFontInfo(mDefaultFont).pixelSize() };
}

const char* SuHtmlContainer::get_default_font_name() const
{
    return mDefaultFontFamily.constData();
}

void SuHtmlContainer::draw_list_marker(litehtml::uint_ptr hdc,
                                       const litehtml::list_marker& marker,
                                       const litehtml::clipping* clip)
{
    QPainter* painter = toPainter(hdc);
    if (!painter)
    {
        return;
    }
    painter->save();
    applyClipping(painter, clip);
    if (marker.image_id)
    {
        if (const QImage* image = this->image(*marker.image_id); image && !image->isNull())
        {
            painter->drawImage(toRectF(marker.pos), *image);
        }
    }
    else
    {
        const QRectF rect = toRectF(marker.pos);
        painter->setPen(Qt::NoPen);
        painter->setBrush(resolveColor(marker.color));
        switch (marker.marker_type)
        {
        case litehtml::list_style_type_square:
            painter->drawRect(rect);
            break;
        case litehtml::list_style_type_disc:
            painter->drawEllipse(rect);
            break;
        case litehtml::list_style_type_circle:
            painter->setBrush(Qt::NoBrush);
            painter->setPen(QPen { resolveColor(marker.color), 1.0 });
            painter->drawEllipse(rect.adjusted(0.5, 0.5, -0.5, -0.5));
            break;
        default:
            break;
        }
    }
    painter->restore();
}

QUrl SuHtmlContainer::resolveImageUrl(const std::string& src, const std::string& baseurl) const
{
    const QString source = QString::fromStdString(src);
    if (source.isEmpty())
    {
        return {};
    }
    QUrl url { source, QUrl::TolerantMode };
    if (url.isRelative())
    {
        QUrl base = mBaseUrl;
        if (!baseurl.empty())
        {
            QUrl explicitBase { QString::fromStdString(baseurl), QUrl::TolerantMode };
            base = explicitBase.isRelative() ? mBaseUrl.resolved(explicitBase) : explicitBase;
        }
        if (base.isValid() && !base.isEmpty())
        {
            url = base.resolved(url);
        }
        else if (source.startsWith(QLatin1Char('/')))
        {
            url = QUrl::fromLocalFile(source);
        }
    }
    return url;
}

QImage* SuHtmlContainer::image(uint64_t id)
{
    auto it = mImages.find(id);
    return it == mImages.end() ? nullptr : &it.value();
}

litehtml::uint_ptr
SuHtmlContainer::load_image(const std::string& src, const std::string& baseurl, bool /*redrawOnReady*/)
{
    const QUrl url = resolveImageUrl(src, baseurl);
    const QString key = url.isValid() ? url.toEncoded() : QString::fromStdString(src);
    const auto known = mImageIds.constFind(key);
    if (known != mImageIds.constEnd())
    {
        return static_cast<litehtml::uint_ptr>(known.value());
    }
    const uint64_t id = mNextImageId++;
    mImageIds.insert(key, id);

    QImage loaded;
    const QString scheme = url.scheme().toLower();
    if (url.isLocalFile() || scheme.isEmpty())
    {
        QString path = url.isLocalFile() ? url.toLocalFile() : url.path();
        if (!path.isEmpty())
        {
            QImageReader reader { path };
            reader.setAutoTransform(true);
            loaded = reader.read();
        }
    }
    // Remote schemes (http, https, data, ...) are intentionally not fetched: the view is offline
    // by default and untrusted Markdown must not trigger network requests just by being previewed.
    mImages.insert(id, loaded);
    return static_cast<litehtml::uint_ptr>(id);
}

void SuHtmlContainer::get_image_size(litehtml::uint_ptr imageId, litehtml::size& sz)
{
    const QImage* img = image(static_cast<uint64_t>(imageId));
    if (!img || img->isNull())
    {
        sz = {};
        return;
    }
    sz = { static_cast<float>(img->width()), static_cast<float>(img->height()) };
}

void SuHtmlContainer::draw_image(litehtml::uint_ptr hdc,
                                 const litehtml::background_layer& layer,
                                 litehtml::uint_ptr imageId,
                                 const litehtml::clipping* clip)
{
    QPainter* painter = toPainter(hdc);
    const QImage* img = image(static_cast<uint64_t>(imageId));
    if (!painter || !img || img->isNull())
    {
        return;
    }
    painter->save();
    painter->setRenderHint(QPainter::SmoothPixmapTransform, true);
    applyClipping(painter, clip);
    applyLayerClip(painter, layer);

    const QRectF target = toRectF(layer.origin_box);
    if (target.width() <= 0 || target.height() <= 0)
    {
        painter->restore();
        return;
    }
    if (layer.repeat == litehtml::background_repeat_no_repeat)
    {
        painter->drawImage(target, *img, QRectF { img->rect() });
    }
    else
    {
        QImage tile = img->size() == target.size().toSize() ?
                          *img :
                          img->scaled(target.size().toSize(), Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        QBrush brush { tile };
        painter->setBrushOrigin(target.topLeft());
        painter->fillRect(toRectF(layer.clip_box), brush);
    }
    painter->restore();
}

void SuHtmlContainer::draw_solid_fill(litehtml::uint_ptr hdc,
                                      const litehtml::background_layer& layer,
                                      const litehtml::web_color& color,
                                      const litehtml::clipping* clip)
{
    QPainter* painter = toPainter(hdc);
    if (!painter || color.alpha == 0)
    {
        return;
    }
    painter->save();
    applyClipping(painter, clip);
    applyLayerClip(painter, layer);
    painter->fillRect(toRectF(layer.border_box), resolveColor(color));
    painter->restore();
}

void SuHtmlContainer::draw_linear_gradient(litehtml::uint_ptr hdc,
                                           const litehtml::background_layer& layer,
                                           const litehtml::background_layer::linear_gradient& gradient,
                                           const litehtml::clipping* clip)
{
    QPainter* painter = toPainter(hdc);
    if (!painter)
    {
        return;
    }
    painter->save();
    applyClipping(painter, clip);
    applyLayerClip(painter, layer);
    QLinearGradient linear { QPointF { static_cast<float>(gradient.start.x), static_cast<float>(gradient.start.y) },
                             QPointF { static_cast<float>(gradient.end.x), static_cast<float>(gradient.end.y) } };
    addColorStops(linear, gradient.color_points);
    painter->fillRect(toRectF(layer.border_box), linear);
    painter->restore();
}

void SuHtmlContainer::draw_radial_gradient(litehtml::uint_ptr hdc,
                                           const litehtml::background_layer& layer,
                                           const litehtml::background_layer::radial_gradient& gradient,
                                           const litehtml::clipping* clip)
{
    QPainter* painter = toPainter(hdc);
    if (!painter)
    {
        return;
    }
    painter->save();
    applyClipping(painter, clip);
    applyLayerClip(painter, layer);
    const QPointF center { static_cast<float>(gradient.position.x), static_cast<float>(gradient.position.y) };
    const qreal radius = static_cast<float>(gradient.radius.x);
    QRadialGradient radial { center, radius > 0 ? radius : 1.0 };
    addColorStops(radial, gradient.color_points);
    painter->fillRect(toRectF(layer.border_box), radial);
    painter->restore();
}

void SuHtmlContainer::draw_conic_gradient(litehtml::uint_ptr hdc,
                                          const litehtml::background_layer& layer,
                                          const litehtml::background_layer::conic_gradient& gradient,
                                          const litehtml::clipping* clip)
{
    QPainter* painter = toPainter(hdc);
    if (!painter)
    {
        return;
    }
    painter->save();
    applyClipping(painter, clip);
    applyLayerClip(painter, layer);
    const QPointF center { static_cast<float>(gradient.position.x), static_cast<float>(gradient.position.y) };
    QConicalGradient conic { center, gradient.angle };
    addColorStops(conic, gradient.color_points);
    painter->fillRect(toRectF(layer.border_box), conic);
    painter->restore();
}

void SuHtmlContainer::draw_borders(litehtml::uint_ptr hdc,
                                   const litehtml::borders& borders,
                                   const litehtml::position& drawPos,
                                   bool /*root*/,
                                   const litehtml::clipping* clip)
{
    QPainter* painter = toPainter(hdc);
    if (!painter || !borders.is_visible())
    {
        return;
    }
    painter->save();
    applyClipping(painter, clip);

    const QRectF box = toRectF(drawPos);
    const bool topVisible = isVisibleBorder(borders.top);
    const bool rightVisible = isVisibleBorder(borders.right);
    const bool bottomVisible = isVisibleBorder(borders.bottom);
    const bool leftVisible = isVisibleBorder(borders.left);

    const bool uniform =
        topVisible && rightVisible && bottomVisible && leftVisible &&
        borders.top.style == litehtml::border_style_solid && borders.right.style == litehtml::border_style_solid &&
        borders.bottom.style == litehtml::border_style_solid && borders.left.style == litehtml::border_style_solid &&
        borders.top.width == borders.right.width && borders.top.width == borders.bottom.width &&
        borders.top.width == borders.left.width && borders.top.color == borders.right.color &&
        borders.top.color == borders.bottom.color && borders.top.color == borders.left.color;
    if (uniform && hasRadius(borders.radius))
    {
        const qreal width = static_cast<float>(borders.top.width);
        QPen pen { resolveColor(borders.top.color), width };
        pen.setJoinStyle(Qt::MiterJoin);
        painter->setPen(pen);
        painter->setBrush(Qt::NoBrush);
        const QRectF strokeRect = box.adjusted(width / 2, width / 2, -width / 2, -width / 2);
        painter->drawPath(roundedPath(strokeRect, borders.radius));
        painter->restore();
        return;
    }

    const auto paintSide = [&](const QRectF& rect, const litehtml::border& border, Qt::Orientation orientation)
    {
        if (!isVisibleBorder(border))
        {
            return;
        }
        const QColor color = resolveColor(border.color);
        if (border.style == litehtml::border_style_solid)
        {
            painter->fillRect(rect, color);
            return;
        }
        QPen pen { color, static_cast<float>(border.width), penStyle(border.style) };
        painter->setPen(pen);
        if (orientation == Qt::Horizontal)
        {
            const qreal y = rect.center().y();
            painter->drawLine(QPointF { rect.left(), y }, QPointF { rect.right(), y });
        }
        else
        {
            const qreal x = rect.center().x();
            painter->drawLine(QPointF { x, rect.top() }, QPointF { x, rect.bottom() });
        }
    };

    const qreal top = static_cast<float>(borders.top.width);
    const qreal right = static_cast<float>(borders.right.width);
    const qreal bottom = static_cast<float>(borders.bottom.width);
    const qreal left = static_cast<float>(borders.left.width);
    paintSide(QRectF { box.left(), box.top(), box.width(), top }, borders.top, Qt::Horizontal);
    paintSide(QRectF { box.left(), box.bottom() - bottom, box.width(), bottom }, borders.bottom, Qt::Horizontal);
    paintSide(QRectF { box.left(), box.top(), left, box.height() }, borders.left, Qt::Vertical);
    paintSide(QRectF { box.right() - right, box.top(), right, box.height() }, borders.right, Qt::Vertical);

    painter->restore();
}

void SuHtmlContainer::draw_scrollbar(litehtml::uint_ptr hdc,
                                     litehtml::scrollbar_type type,
                                     const litehtml::position& pos,
                                     const litehtml::position& thumbPos,
                                     const litehtml::web_color& colorTrack,
                                     const litehtml::web_color& colorThumb,
                                     const litehtml::clipping* clip)
{
    QPainter* painter = toPainter(hdc);
    if (!painter)
    {
        return;
    }
    painter->save();
    applyClipping(painter, clip);
    const QRectF track = toRectF(pos);
    const QRectF thumb = toRectF(thumbPos);
    painter->setClipRect(track, Qt::IntersectClip);
    painter->setPen(Qt::NoPen);
    const bool thin = type == litehtml::scrollbar_vertical_thin || type == litehtml::scrollbar_horizontal_thin;
    const qreal radius = std::min(track.width(), track.height()) / 2.0;
    if (!thin && colorTrack.alpha > 0)
    {
        painter->setBrush(toColor(colorTrack));
        painter->drawRoundedRect(track, radius, radius);
    }
    if (colorThumb.alpha > 0)
    {
        painter->setBrush(toColor(colorThumb));
        painter->drawRoundedRect(thumb, radius, radius);
    }
    painter->restore();
}

void SuHtmlContainer::draw_combobox_marker(litehtml::uint_ptr hdc,
                                           const litehtml::position& pos,
                                           const litehtml::web_color& color,
                                           const litehtml::clipping* clip)
{
    QPainter* painter = toPainter(hdc);
    if (!painter || pos.width.value() <= 0.0f || pos.height.value() <= 0.0f)
    {
        return;
    }
    painter->save();
    applyClipping(painter, clip);
    const QRectF rect = toRectF(pos);
    const qreal stroke = std::max(1.0, rect.height() / 3.0);
    const qreal inset = stroke / 2.0;
    QPen pen { resolveColor(color), stroke };
    pen.setCapStyle(Qt::RoundCap);
    pen.setJoinStyle(Qt::RoundJoin);
    painter->setPen(pen);
    painter->drawPolyline(QPolygonF {
        QPointF { rect.left() + inset, rect.top() + inset },
        QPointF { rect.center().x(), rect.bottom() - inset },
        QPointF { rect.right() - inset, rect.top() + inset },
    });
    painter->restore();
}

void SuHtmlContainer::draw_checkbox_marker(litehtml::uint_ptr hdc,
                                           const litehtml::position& pos,
                                           const litehtml::web_color& color,
                                           const litehtml::clipping* clip)
{
    QPainter* painter = toPainter(hdc);
    if (!painter || pos.width.value() <= 0.0f || pos.height.value() <= 0.0f)
    {
        return;
    }
    painter->save();
    applyClipping(painter, clip);
    const QRectF rect = toRectF(pos);
    QPen pen { resolveColor(color), std::max(1.0, rect.height() / 6.0) };
    pen.setCapStyle(Qt::RoundCap);
    pen.setJoinStyle(Qt::RoundJoin);
    painter->setPen(pen);
    painter->drawPolyline(QPolygonF {
        QPointF { rect.left() + rect.width() * 0.2, rect.center().y() },
        QPointF { rect.left() + rect.width() * 0.42, rect.bottom() - rect.height() * 0.2 },
        QPointF { rect.right() - rect.width() * 0.18, rect.top() + rect.height() * 0.22 },
    });
    painter->restore();
}

void SuHtmlContainer::set_caption(const char* caption)
{
    if (mCaptionCallback)
    {
        mCaptionCallback(QString::fromUtf8(caption ? caption : ""));
    }
}

void SuHtmlContainer::set_base_url(const char* baseUrl)
{
    if (mBaseUrl.isEmpty() || !baseUrl)
    {
        if (baseUrl)
        {
            setBaseUrl(QUrl { QString::fromUtf8(baseUrl), QUrl::TolerantMode });
        }
        return;
    }
    const QUrl explicitUrl { QString::fromUtf8(baseUrl), QUrl::TolerantMode };
    mBaseUrl = explicitUrl.isRelative() ? mBaseUrl.resolved(explicitUrl) : explicitUrl;
}

void SuHtmlContainer::link(const std::shared_ptr<litehtml::document>& /*doc*/, const litehtml::element::ptr& /*el*/)
{
    // Stylesheets referenced from raw HTML are not fetched (offline by default).
}

void SuHtmlContainer::on_anchor_click(const char* url, const litehtml::element::ptr& /*el*/)
{
    if (!url || !mLinkClickedCallback)
    {
        return;
    }
    QUrl target { QString::fromUtf8(url), QUrl::TolerantMode };
    if (target.isRelative() && mBaseUrl.isValid() && !mBaseUrl.isEmpty())
    {
        target = mBaseUrl.resolved(target);
    }
    mLinkClickedCallback(target);
}

bool SuHtmlContainer::on_element_click(const litehtml::element::ptr& el)
{
    if (!el)
    {
        return false;
    }
    const char* tagName = el->get_tagName();
    if (!tagName || QString::fromUtf8(tagName).compare(QLatin1String("img"), Qt::CaseInsensitive) != 0)
    {
        return false;
    }
    bool insideLink = false;
    for (litehtml::element::ptr parent = el->parent(); parent; parent = parent->parent())
    {
        const char* parentTag = parent->get_tagName();
        if (parentTag && QString::fromUtf8(parentTag).compare(QLatin1String("a"), Qt::CaseInsensitive) == 0 &&
            parent->get_attr("href"))
        {
            insideLink = true;
            break;
        }
    }
    if (insideLink && !mCtrlClick)
    {
        // A normal click on a linked image follows the link; Ctrl+click opens the image itself.
        return false;
    }
    const char* src = el->get_attr("src");
    if (!src || !*src || !mImageClickedCallback)
    {
        return false;
    }
    const QUrl url = resolveImageUrl(src, std::string {});
    if (!url.isValid() || url.isEmpty())
    {
        return false;
    }
    mImageClickedCallback(url);
    return true;
}

void SuHtmlContainer::on_mouse_event(const litehtml::element::ptr& /*el*/, litehtml::mouse_event /*event*/)
{
}

void SuHtmlContainer::set_cursor(const char* cursor)
{
    if (mCursorCallback)
    {
        mCursorCallback(cursorShapeFor(QString::fromUtf8(cursor ? cursor : "")));
    }
}

void SuHtmlContainer::transform_text(std::string& text, litehtml::text_transform tt)
{
    if (tt == litehtml::text_transform_none || text.empty())
    {
        return;
    }
    QString value = QString::fromUtf8(text.data(), static_cast<qsizetype>(text.size()));
    switch (tt)
    {
    case litehtml::text_transform_uppercase:
        value = value.toUpper();
        break;
    case litehtml::text_transform_lowercase:
        value = value.toLower();
        break;
    case litehtml::text_transform_capitalize:
    {
        bool start = true;
        for (qsizetype i = 0; i < value.size(); ++i)
        {
            QChar& ch = value[i];
            if (ch.isLetterOrNumber())
            {
                if (start)
                {
                    ch = ch.toUpper();
                    start = false;
                }
            }
            else if (ch.isSpace() || ch == QLatin1Char('-') || ch == QLatin1Char('/'))
            {
                start = true;
            }
        }
        break;
    }
    default:
        break;
    }
    text = value.toUtf8().toStdString();
}

void SuHtmlContainer::import_css(std::string& /*text*/, const std::string& /*url*/, std::string& /*baseurl*/)
{
    // @import from untrusted HTML is not fetched (offline by default).
}

void SuHtmlContainer::get_viewport(litehtml::position& viewport) const
{
    viewport = litehtml::position { mViewportX, mViewportY, mViewportWidth, mViewportHeight };
}

litehtml::element::ptr SuHtmlContainer::create_element(const char* /*tagName*/,
                                                       const litehtml::string_map& /*attributes*/,
                                                       const std::shared_ptr<litehtml::document>& /*doc*/)
{
    return nullptr;
}

void SuHtmlContainer::get_media_features(litehtml::media_features& media) const
{
    const QScreen* screen = QGuiApplication::primaryScreen();
    media.type = litehtml::media_type_screen;
    media.width = mViewportWidth;
    media.height = mViewportHeight;
    media.device_width = screen ? screen->availableGeometry().width() : mViewportWidth;
    media.device_height = screen ? screen->availableGeometry().height() : mViewportHeight;
    media.color = 8;
    media.color_index = 256;
    media.monochrome = 0;
    media.resolution = screen ? static_cast<int>(std::lround(screen->logicalDotsPerInch())) : 96;
    media.hover = litehtml::media_hover_hover;
    media.any_hover = litehtml::media_hover_hover;
    media.pointer = litehtml::media_pointer_fine;
    media.any_pointer = litehtml::media_pointer_fine;
}

void SuHtmlContainer::get_language(std::string& language, std::string& culture) const
{
    const QLocale locale = QLocale::system();
    const QString name = locale.name();
    const QStringList parts = name.split('_');
    language = (parts.value(0, QStringLiteral("en"))).toStdString();
    culture = parts.value(1).toStdString();
}
