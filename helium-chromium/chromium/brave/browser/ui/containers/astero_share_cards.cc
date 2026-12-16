// Copyright (c) 2026 The Brave Authors. All rights reserved.
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this file,
// You can obtain one at https://mozilla.org/MPL/2.0/.

#include "brave/browser/ui/containers/astero_share_cards.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/functional/bind.h"
#include "base/i18n/rtl.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "base/time/time.h"
#include "brave/components/containers/core/browser/pref_names.h"
#include "cc/paint/paint_canvas.h"
#include "cc/paint/paint_flags.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/navigator/browser_navigator.h"
#include "chrome/browser/ui/navigator/browser_navigator_params.h"
#include "chrome/common/webui_url_constants.h"
#include "components/prefs/pref_service.h"
#include "components/viz/common/frame_sinks/copy_output_result.h"
#include "content/public/browser/render_widget_host_view.h"
#include "content/public/browser/web_contents.h"
#include "third_party/skia/include/core/SkBitmap.h"
#include "third_party/skia/include/core/SkColor.h"
#include "third_party/skia/include/core/SkRRect.h"
#include "third_party/skia/include/core/SkRect.h"
#include "ui/base/clipboard/clipboard_buffer.h"
#include "ui/base/clipboard/scoped_clipboard_writer.h"
#include "ui/base/window_open_disposition.h"
#include "ui/gfx/canvas.h"
#include "ui/gfx/font.h"
#include "ui/gfx/font_list.h"
#include "ui/gfx/geometry/point.h"
#include "ui/gfx/geometry/point_f.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/gfx/geometry/size.h"
#include "ui/gfx/geometry/vector2d.h"
#include "ui/gfx/image/image_skia.h"
#include "ui/gfx/shadow_value.h"
#include "ui/gfx/skia_paint_util.h"
#include "url/gurl.h"

namespace containers {

namespace {

constexpr char16_t kAsteroBadgeText[] =
    u"ASTERO  \u00B7  barsikpg.github.io/astero-browser";

bool ShouldShowAsteroBadge(Profile* profile) {
  if (!profile || !profile->GetPrefs()) {
    return true;
  }
  return profile->GetPrefs()->GetBoolean(prefs::kAsteroShareBadgeEnabled);
}

std::u16string FormatCleanHost(const GURL& url) {
  if (!url.is_valid()) {
    return std::u16string();
  }
  std::string_view host = url.host();
  if (host.starts_with("www.")) {
    host.remove_prefix(4);
  }
  return base::UTF8ToUTF16(host);
}

void DrawAsteroBackdrop(gfx::Canvas* canvas, int width, int height) {
  cc::PaintFlags bg_flags;
  bg_flags.setAntiAlias(true);
  bg_flags.setStyle(cc::PaintFlags::kFill_Style);
  bg_flags.setShader(gfx::CreateGradientShader(
      gfx::Point(0, 0), gfx::Point(width, height),
      SkColorSetRGB(0x08, 0x0B, 0x15), SkColorSetRGB(0x13, 0x1C, 0x33)));
  canvas->DrawRect(gfx::Rect(0, 0, width, height), bg_flags);

  // Subtle celestial stars in the backdrop.
  cc::PaintFlags star_flags;
  star_flags.setAntiAlias(true);
  star_flags.setColor(SkColorSetARGB(0x66, 0xE6, 0xEE, 0xFF));
  constexpr std::array<std::pair<float, float>, 8> kStars = {{
      {0.08f, 0.14f}, {0.19f, 0.08f}, {0.34f, 0.11f}, {0.67f, 0.09f},
      {0.84f, 0.16f}, {0.93f, 0.28f}, {0.11f, 0.86f}, {0.88f, 0.88f},
  }};
  for (const auto& [fx, fy] : kStars) {
    canvas->DrawCircle(gfx::PointF(width * fx, height * fy), 1.4f, star_flags);
  }
}

void DrawSubtleBadge(gfx::Canvas* canvas, int right_x, int bottom_y) {
  const gfx::FontList badge_font =
      gfx::FontList().Derive(0, gfx::Font::NORMAL, gfx::Font::Weight::SEMIBOLD);
  const gfx::Rect text_rect(right_x - 360, bottom_y - 24, 360, 22);
  canvas->DrawStringRectWithFlags(
      kAsteroBadgeText, badge_font, SkColorSetARGB(0xB8, 0xC8, 0xD8, 0xFF),
      text_rect,
      gfx::Canvas::TEXT_ALIGN_RIGHT | gfx::Canvas::NO_SUBPIXEL_RENDERING);
}

void OnSurfaceCaptured(GURL page_url,
                       bool show_badge,
                       const content::CopyFromSurfaceResult& result) {
  if (!result.has_value() || result->bitmap.drawsNothing()) {
    return;
  }

  const SkBitmap& src = result->bitmap;
  const int src_w = src.width();
  const int src_h = src.height();
  if (src_w <= 0 || src_h <= 0) {
    return;
  }

  // Cap output content width so high-DPI captures stay fast on the clipboard.
  constexpr int kMaxContentWidth = 1600;
  int draw_w = src_w;
  int draw_h = src_h;
  if (draw_w > kMaxContentWidth) {
    draw_h = std::max(1, static_cast<int>(static_cast<int64_t>(draw_h) *
                                          kMaxContentWidth / draw_w));
    draw_w = kMaxContentWidth;
  }

  constexpr int kPadX = 56;
  constexpr int kPadTop = 48;
  constexpr int kPadBottom = 58;
  constexpr int kBarHeight = 36;
  constexpr int kRadius = 14;

  const int frame_w = draw_w;
  const int frame_h = kBarHeight + draw_h;
  const int total_w = frame_w + kPadX * 2;
  const int total_h = frame_h + kPadTop + kPadBottom;

  gfx::Canvas canvas(gfx::Size(total_w, total_h), 1.0f, /*is_opaque=*/true);
  DrawAsteroBackdrop(&canvas, total_w, total_h);

  const gfx::Rect frame_rect(kPadX, kPadTop, frame_w, frame_h);

  // Soft elevation shadow beneath the window card.
  cc::PaintFlags shadow_flags;
  shadow_flags.setAntiAlias(true);
  shadow_flags.setColor(SkColorSetRGB(0x0D, 0x11, 0x1C));
  shadow_flags.setLooper(gfx::CreateShadowDrawLooper({
      gfx::ShadowValue(gfx::Vector2d(0, 22), 54.0,
                       SkColorSetARGB(0xA0, 0x00, 0x00, 0x00)),
      gfx::ShadowValue(gfx::Vector2d(0, 4), 14.0,
                       SkColorSetARGB(0x60, 0x00, 0x00, 0x00)),
  }));
  canvas.DrawRoundRect(frame_rect, kRadius, shadow_flags);

  // Clip everything inside the rounded window frame.
  canvas.sk_canvas()->save();
  const SkRRect clip_rrect = SkRRect::MakeRectXY(
      SkRect::MakeXYWH(frame_rect.x(), frame_rect.y(), frame_rect.width(),
                       frame_rect.height()),
      kRadius, kRadius);
  canvas.sk_canvas()->clipRRect(clip_rrect, /*do_anti_alias=*/true);

  // Sleek macOS/Safari-style dark top chrome bar.
  canvas.FillRect(gfx::Rect(kPadX, kPadTop, frame_w, kBarHeight),
                  SkColorSetRGB(0x11, 0x16, 0x24));

  // Three subtle window dots on the left of the header bar.
  constexpr std::array<SkColor, 3> kDotColors = {
      SkColorSetARGB(0x88, 0xFF, 0x5F, 0x57),
      SkColorSetARGB(0x88, 0xFE, 0xBC, 0x2E),
      SkColorSetARGB(0x88, 0x28, 0xC8, 0x40),
  };
  for (size_t i = 0; i < kDotColors.size(); ++i) {
    cc::PaintFlags dot_flags;
    dot_flags.setAntiAlias(true);
    dot_flags.setColor(kDotColors[i]);
    canvas.DrawCircle(
        gfx::PointF(kPadX + 20 + static_cast<int>(i) * 16,
                    kPadTop + kBarHeight / 2.0f),
        4.5f, dot_flags);
  }

  // Centered clean domain name in the chrome bar.
  const std::u16string host = FormatCleanHost(page_url);
  if (!host.empty()) {
    const gfx::FontList host_font = gfx::FontList().Derive(
        0, gfx::Font::NORMAL, gfx::Font::Weight::MEDIUM);
    canvas.DrawStringRectWithFlags(
        host, host_font, SkColorSetARGB(0xB8, 0xE6, 0xEC, 0xF8),
        gfx::Rect(kPadX + 80, kPadTop, frame_w - 160, kBarHeight),
        gfx::Canvas::TEXT_ALIGN_CENTER | gfx::Canvas::NO_SUBPIXEL_RENDERING);
  }

  // Subtle 1px divider between top bar and webpage screenshot.
  canvas.FillRect(gfx::Rect(kPadX, kPadTop + kBarHeight - 1, frame_w, 1),
                  SkColorSetARGB(0x1F, 0xD7, 0xE4, 0xFF));

  // Draw the captured webpage surface.
  canvas.DrawImageInt(gfx::ImageSkia::CreateFrom1xBitmap(src), 0, 0, src_w,
                      src_h, kPadX, kPadTop + kBarHeight, draw_w, draw_h,
                      /*filter=*/true);
  canvas.sk_canvas()->restore();

  // Crisp 1px outer hairline border around the rounded frame.
  cc::PaintFlags border_flags;
  border_flags.setAntiAlias(true);
  border_flags.setStyle(cc::PaintFlags::kStroke_Style);
  border_flags.setStrokeWidth(1.0f);
  border_flags.setColor(SkColorSetARGB(0x30, 0xD7, 0xE4, 0xFF));
  canvas.DrawRoundRect(frame_rect, kRadius, border_flags);

  if (show_badge) {
    DrawSubtleBadge(&canvas, total_w - kPadX, total_h - 18);
  }

  ui::ScopedClipboardWriter writer(ui::ClipboardBuffer::kCopyPaste);
  writer.WriteImage(canvas.GetBitmap());
}

}  // namespace

std::u16string GetAsteroShareLabel(AsteroShareLabel label) {
  const std::string locale =
      base::ToLowerASCII(base::i18n::GetConfiguredLocale());
  const bool is_ru = locale.starts_with("ru");
  const bool is_uk = locale.starts_with("uk");
  const bool is_fi = locale.starts_with("fi");
  const bool is_de = locale.starts_with("de");
  const bool is_fr = locale.starts_with("fr");
  const bool is_es = locale.starts_with("es");

  switch (label) {
    case AsteroShareLabel::kShareTabs:
      if (is_ru) {
        return u"Поделиться вкладками (ASTERO Pack)...";
      }
      if (is_uk) {
        return u"Поділитися вкладками (ASTERO Pack)...";
      }
      if (is_fi) {
        return u"Jaa välilehdet (ASTERO Pack)...";
      }
      if (is_de) {
        return u"Offene Tabs als ASTERO Pack teilen...";
      }
      if (is_fr) {
        return u"Partager les onglets (ASTERO Pack)...";
      }
      if (is_es) {
        return u"Compartir pestañas (ASTERO Pack)...";
      }
      return u"Share Open Tabs as ASTERO Pack...";

    case AsteroShareLabel::kScreenshot:
      if (is_ru) {
        return u"Красивый скриншот ASTERO (в буфер)";
      }
      if (is_uk) {
        return u"Красивий скріншот ASTERO (у буфер)";
      }
      if (is_fi) {
        return u"Kaunis ASTERO-kuvakaappaus";
      }
      if (is_de) {
        return u"ASTERO-Screenshot aufnehmen";
      }
      if (is_fr) {
        return u"Capture ASTERO encadrée";
      }
      if (is_es) {
        return u"Captura ASTERO enmarcada";
      }
      return u"Capture ASTERO Screenshot";

    case AsteroShareLabel::kQuoteCard:
      if (is_ru) {
        return u"Скопировать как карточку цитаты ASTERO";
      }
      if (is_uk) {
        return u"Скопіювати як картку цитати ASTERO";
      }
      if (is_fi) {
        return u"Kopioi ASTERO-lainauskorttina";
      }
      if (is_de) {
        return u"Als ASTERO-Zitatkarte kopieren";
      }
      if (is_fr) {
        return u"Copier en carte de citation ASTERO";
      }
      if (is_es) {
        return u"Copiar como tarjeta de cita ASTERO";
      }
      return u"Copy as ASTERO Quote Card";

    case AsteroShareLabel::kShieldVpn:
      if (is_ru) {
        return u"ASTERO Shield VPN (Alt+V)";
      }
      if (is_uk) {
        return u"ASTERO Shield VPN (Alt+V)";
      }
      if (is_fi) {
        return u"ASTERO Shield VPN (Alt+V)";
      }
      if (is_de) {
        return u"ASTERO Shield VPN (Alt+V)";
      }
      if (is_fr) {
        return u"ASTERO Shield VPN (Alt+V)";
      }
      if (is_es) {
        return u"ASTERO Shield VPN (Alt+V)";
      }
      return u"ASTERO Shield VPN (Alt+V)";

    case AsteroShareLabel::kRamRadar:
      if (is_ru) {
        return u"Гиперсон и Радар ОЗУ (Alt+R)";
      }
      if (is_uk) {
        return u"Гіперсон і Радар ОЗП (Alt+R)";
      }
      if (is_fi) {
        return u"Hyper-Sleep ja RAM-tutka (Alt+R)";
      }
      if (is_de) {
        return u"Hyper-Sleep & RAM-Radar (Alt+R)";
      }
      if (is_fr) {
        return u"Hyper-Sleep & Radar RAM (Alt+R)";
      }
      if (is_es) {
        return u"Hyper-Sleep y Radar RAM (Alt+R)";
      }
      return u"Hyper-Sleep & RAM Radar (Alt+R)";
  }
}

void OpenShareTabsPanel(BrowserWindowInterface* browser, Profile* profile) {
  const GURL share_url(std::string(chrome::kChromeUINewTabPageURL) + "#share");
  if (browser) {
    NavigateParams params(browser, share_url, ui::PAGE_TRANSITION_TYPED);
    params.disposition = WindowOpenDisposition::kNewForegroundTab;
    Navigate(&params);
  } else if (profile) {
    NavigateParams params(profile, share_url, ui::PAGE_TRANSITION_TYPED);
    params.disposition = WindowOpenDisposition::kNewForegroundTab;
    Navigate(&params);
  }
}

void OpenShieldVpnPanel(BrowserWindowInterface* browser, Profile* profile) {
  const GURL vpn_url(std::string(chrome::kChromeUINewTabPageURL) + "#vpn");
  if (browser) {
    NavigateParams params(browser, vpn_url, ui::PAGE_TRANSITION_TYPED);
    params.disposition = WindowOpenDisposition::kNewForegroundTab;
    Navigate(&params);
  } else if (profile) {
    NavigateParams params(profile, vpn_url, ui::PAGE_TRANSITION_TYPED);
    params.disposition = WindowOpenDisposition::kNewForegroundTab;
    Navigate(&params);
  }
}

void OpenRamRadarPanel(BrowserWindowInterface* browser, Profile* profile) {
  const GURL radar_url(std::string(chrome::kChromeUINewTabPageURL) + "#radar");
  if (browser) {
    NavigateParams params(browser, radar_url, ui::PAGE_TRANSITION_TYPED);
    params.disposition = WindowOpenDisposition::kNewForegroundTab;
    Navigate(&params);
  } else if (profile) {
    NavigateParams params(profile, radar_url, ui::PAGE_TRANSITION_TYPED);
    params.disposition = WindowOpenDisposition::kNewForegroundTab;
    Navigate(&params);
  }
}

void CaptureBeautifulScreenshot(content::WebContents* web_contents,
                                Profile* profile) {
  if (!web_contents) {
    return;
  }
  content::RenderWidgetHostView* rwhv =
      web_contents->GetRenderWidgetHostView();
  if (!rwhv) {
    return;
  }
  const bool show_badge = ShouldShowAsteroBadge(profile);
  const GURL page_url = web_contents->GetVisibleURL();
  rwhv->CopyFromSurface(
      gfx::Rect(), gfx::Size(), base::TimeDelta(),
      base::BindOnce(&OnSurfaceCaptured, page_url, show_badge));
}

void CopyQuoteCardToClipboard(const std::u16string& raw_quote,
                              const GURL& page_url,
                              Profile* profile) {
  std::u16string quote =
      base::CollapseWhitespace(raw_quote, /*trim_sequences_with_line_breaks=*/false);
  if (quote.empty()) {
    return;
  }
  constexpr size_t kMaxChars = 420;
  if (quote.size() > kMaxChars) {
    quote.resize(kMaxChars);
    quote += u"\u2026";
  }

  const bool show_badge = ShouldShowAsteroBadge(profile);

  constexpr int kTotalWidth = 1040;
  constexpr int kOuterPad = 44;
  constexpr int kInnerPadX = 48;
  constexpr int kInnerPadTop = 44;
  constexpr int kInnerPadBottom = 38;
  constexpr int kAccentBarOffset = 22;
  constexpr int kFooterHeight = 46;
  constexpr int kQuoteFlags = gfx::Canvas::MULTI_LINE |
                              gfx::Canvas::CHARACTER_BREAKABLE |
                              gfx::Canvas::TEXT_ALIGN_LEFT |
                              gfx::Canvas::NO_SUBPIXEL_RENDERING;

  const gfx::FontList quote_font =
      gfx::FontList().Derive(10, gfx::Font::NORMAL, gfx::Font::Weight::MEDIUM);
  const gfx::FontList meta_font =
      gfx::FontList().Derive(2, gfx::Font::NORMAL, gfx::Font::Weight::NORMAL);

  const int text_area_w =
      kTotalWidth - kOuterPad * 2 - kInnerPadX * 2 - kAccentBarOffset;
  int measured_w = text_area_w;
  int measured_h = 0;
  const int line_height = quote_font.GetHeight() + 10;
  gfx::Canvas::SizeStringInt(quote, quote_font, &measured_w, &measured_h,
                             line_height, kQuoteFlags);
  const int text_h = std::clamp(measured_h + 12, 84, 560);

  const int card_w = kTotalWidth - kOuterPad * 2;
  const int card_h =
      kInnerPadTop + text_h + 26 + kFooterHeight + kInnerPadBottom;
  const int total_h = card_h + kOuterPad * 2;

  gfx::Canvas canvas(gfx::Size(kTotalWidth, total_h), 1.0f,
                     /*is_opaque=*/true);
  DrawAsteroBackdrop(&canvas, kTotalWidth, total_h);

  const gfx::Rect card_rect(kOuterPad, kOuterPad, card_w, card_h);

  cc::PaintFlags card_flags;
  card_flags.setAntiAlias(true);
  card_flags.setColor(SkColorSetARGB(0xEE, 0x0D, 0x11, 0x1D));
  card_flags.setLooper(gfx::CreateShadowDrawLooper({
      gfx::ShadowValue(gfx::Vector2d(0, 18), 44.0,
                       SkColorSetARGB(0x90, 0x00, 0x00, 0x00)),
  }));
  canvas.DrawRoundRect(card_rect, 18, card_flags);

  cc::PaintFlags border_flags;
  border_flags.setAntiAlias(true);
  border_flags.setStyle(cc::PaintFlags::kStroke_Style);
  border_flags.setStrokeWidth(1.0f);
  border_flags.setColor(SkColorSetARGB(0x28, 0xD7, 0xE4, 0xFF));
  canvas.DrawRoundRect(card_rect, 18, border_flags);

  // Left vertical celestial accent bar beside the quote.
  const int text_x = kOuterPad + kInnerPadX + kAccentBarOffset;
  const int text_y = kOuterPad + kInnerPadTop;
  cc::PaintFlags accent_flags;
  accent_flags.setAntiAlias(true);
  accent_flags.setColor(SkColorSetRGB(0x7D, 0xA2, 0xFF));
  canvas.DrawRoundRect(
      gfx::Rect(kOuterPad + kInnerPadX, text_y + 4, 4, text_h - 8), 2,
      accent_flags);

  // Quote body text.
  canvas.DrawStringRectWithFlags(
      quote, quote_font, SkColorSetRGB(0xF3, 0xF5, 0xF9),
      gfx::Rect(text_x, text_y, text_area_w, text_h), kQuoteFlags);

  // Subtle horizontal divider above the card footer.
  const int footer_y = text_y + text_h + 26;
  canvas.FillRect(
      gfx::Rect(kOuterPad + kInnerPadX, footer_y, card_w - kInnerPadX * 2, 1),
      SkColorSetARGB(0x1C, 0xD7, 0xE4, 0xFF));

  // Clean source domain on the bottom-left.
  const std::u16string host = FormatCleanHost(page_url);
  if (!host.empty()) {
    canvas.DrawStringRectWithFlags(
        host, meta_font, SkColorSetRGB(0x8F, 0x98, 0xAB),
        gfx::Rect(kOuterPad + kInnerPadX, footer_y + 14, 420, 26),
        gfx::Canvas::TEXT_ALIGN_LEFT | gfx::Canvas::NO_SUBPIXEL_RENDERING);
  }

  // Subtle ASTERO mark on the bottom-right (if enabled).
  if (show_badge) {
    DrawSubtleBadge(&canvas, kOuterPad + card_w - kInnerPadX,
                    footer_y + 38);
  }

  ui::ScopedClipboardWriter writer(ui::ClipboardBuffer::kCopyPaste);
  writer.WriteImage(canvas.GetBitmap());
}

}  // namespace containers
