// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <QByteArray>
#include <QFont>
#include <QHash>
#include <QImage>
#include <QRect>
#include <QRectF>
#include <QString>
#include <QUrl>

#include <litehtml.h>

#include <cstdint>
#include <functional>

/**
 * @class SuHtmlContainer
 * @brief The litehtml document_container backend painted through QPainter.
 *
 * @details litehtml owns HTML parsing, CSS cascade, layout and hit testing. This class owns the
 * platform part: fonts, text and box painting, image loading and the small set of host callbacks
 * (viewport, base URL, links, cursor, caption). It does not own a document; SuHtmlView creates
 * and renders the litehtml document against this container.
 *
 * Images are loaded synchronously from local files under the base URL. Remote schemes are
 * deliberately not fetched; HTML is untrusted input and the preview stays offline by default.
 */
class SuHtmlContainer final : public litehtml::document_container
{
public:
    SuHtmlContainer();
    ~SuHtmlContainer() override;

    void setBaseUrl(const QUrl& url);
    QUrl baseUrl() const;

    void setDefaultFont(const QFont& font);
    QFont defaultFont() const;

    // Viewport origin in document coordinates (the scroll position), and its size in pixels.
    void setViewport(int x, int y, int width, int height);

    // Drops the image cache; called when a new document is parsed.
    void clearImages();

    // Host callbacks. They are invoked synchronously from inside litehtml painting or event code.
    void setRepaintCallback(std::function<void(const QRect& documentRect)> callback);
    void setLinkClickedCallback(std::function<void(const QUrl& url)> callback);
    void setCursorCallback(std::function<void(Qt::CursorShape shape)> callback);
    void setCaptionCallback(std::function<void(const QString& title)> callback);
    void setImageClickedCallback(std::function<void(const QUrl& url)> callback);

    /// The keyboard modifier of the mouse release that is currently being handled. litehtml's
    /// on_element_click() has no modifier argument, so the host records it before on_lbutton_up().
    void setClickModifiers(bool ctrl);

    // litehtml::document_container
    litehtml::uint_ptr create_font(const litehtml::font_description& descr,
                                   const litehtml::document* doc,
                                   litehtml::font_metrics* fm) override;
    void delete_font(litehtml::uint_ptr hFont) override;
    litehtml::pixel_t text_width(const char* text, litehtml::uint_ptr hFont) override;
    void draw_text(litehtml::uint_ptr hdc, const char* text, const litehtml::draw_text_opt& opt) override;
    litehtml::pixel_t pt_to_px(float pt) const override;
    litehtml::pixel_t get_default_font_size() const override;
    const char* get_default_font_name() const override;
    void draw_list_marker(litehtml::uint_ptr hdc,
                          const litehtml::list_marker& marker,
                          const litehtml::clipping* clip) override;
    litehtml::uint_ptr load_image(const std::string& src, const std::string& baseurl, bool redrawOnReady) override;
    void get_image_size(litehtml::uint_ptr imageId, litehtml::size& sz) override;
    void draw_image(litehtml::uint_ptr hdc,
                    const litehtml::background_layer& layer,
                    litehtml::uint_ptr imageId,
                    const litehtml::clipping* clip) override;
    void draw_solid_fill(litehtml::uint_ptr hdc,
                         const litehtml::background_layer& layer,
                         const litehtml::web_color& color,
                         const litehtml::clipping* clip) override;
    void draw_linear_gradient(litehtml::uint_ptr hdc,
                              const litehtml::background_layer& layer,
                              const litehtml::background_layer::linear_gradient& gradient,
                              const litehtml::clipping* clip) override;
    void draw_radial_gradient(litehtml::uint_ptr hdc,
                              const litehtml::background_layer& layer,
                              const litehtml::background_layer::radial_gradient& gradient,
                              const litehtml::clipping* clip) override;
    void draw_conic_gradient(litehtml::uint_ptr hdc,
                             const litehtml::background_layer& layer,
                             const litehtml::background_layer::conic_gradient& gradient,
                             const litehtml::clipping* clip) override;
    void draw_borders(litehtml::uint_ptr hdc,
                      const litehtml::borders& borders,
                      const litehtml::position& drawPos,
                      bool root,
                      const litehtml::clipping* clip) override;
    void draw_scrollbar(litehtml::uint_ptr hdc,
                        litehtml::scrollbar_type type,
                        const litehtml::position& pos,
                        const litehtml::position& thumbPos,
                        const litehtml::web_color& colorTrack,
                        const litehtml::web_color& colorThumb,
                        const litehtml::clipping* clip) override;
    void draw_combobox_marker(litehtml::uint_ptr hdc,
                              const litehtml::position& pos,
                              const litehtml::web_color& color,
                              const litehtml::clipping* clip) override;
    void draw_checkbox_marker(litehtml::uint_ptr hdc,
                              const litehtml::position& pos,
                              const litehtml::web_color& color,
                              const litehtml::clipping* clip) override;
    void set_caption(const char* caption) override;
    void set_base_url(const char* baseUrl) override;
    void link(const std::shared_ptr<litehtml::document>& doc, const litehtml::element::ptr& el) override;
    void on_anchor_click(const char* url, const litehtml::element::ptr& el) override;
    bool on_element_click(const litehtml::element::ptr& el) override;
    void on_mouse_event(const litehtml::element::ptr& el, litehtml::mouse_event event) override;
    void set_cursor(const char* cursor) override;
    void transform_text(std::string& text, litehtml::text_transform tt) override;
    void import_css(std::string& text, const std::string& url, std::string& baseurl) override;
    void get_viewport(litehtml::position& viewport) const override;
    litehtml::element::ptr create_element(const char* tagName,
                                          const litehtml::string_map& attributes,
                                          const std::shared_ptr<litehtml::document>& doc) override;
    void get_media_features(litehtml::media_features& media) const override;
    void get_language(std::string& language, std::string& culture) const override;

private:
    QUrl resolveImageUrl(const std::string& src, const std::string& baseurl) const;
    QImage* image(uint64_t id);

    QFont mDefaultFont;
    QByteArray mDefaultFontFamily;
    QUrl mBaseUrl;
    int mViewportX { 0 };
    int mViewportY { 0 };
    int mViewportWidth { 1 };
    int mViewportHeight { 1 };

    QHash<QString, uint64_t> mImageIds;
    QHash<uint64_t, QImage> mImages;
    uint64_t mNextImageId { 1 };

    std::function<void(const QRect&)> mRepaintCallback;
    std::function<void(const QUrl&)> mLinkClickedCallback;
    std::function<void(Qt::CursorShape)> mCursorCallback;
    std::function<void(const QString&)> mCaptionCallback;
    std::function<void(const QUrl&)> mImageClickedCallback;
    bool mCtrlClick { false };
};
