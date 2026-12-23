// Copyright 2026 The Ripple Browser Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ripple/sidebar/ripple_theme_picker_view.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <utility>

#include "base/functional/bind.h"
#include "base/memory/raw_ptr.h"
#include "base/strings/string_number_conversions.h"
#include "cc/paint/paint_flags.h"
#include "cc/paint/paint_shader.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ripple/sidebar/ripple_spaces_model.h"
#include "chrome/browser/themes/theme_service.h"
#include "chrome/browser/themes/theme_service_factory.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/color/chrome_color_id.h"
#include "components/prefs/pref_service.h"
#include "third_party/skia/include/core/SkPath.h"
#include "third_party/skia/include/core/SkPathBuilder.h"
#include "third_party/skia/include/core/SkRRect.h"
#include "ui/base/cursor/cursor.h"
#include "ui/base/metadata/metadata_header_macros.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/base/mojom/dialog_button.mojom.h"
#include "ui/base/mojom/menu_source_type.mojom.h"
#include "ui/color/color_id.h"
#include "ui/color/color_provider.h"
#include "ui/events/event.h"
#include "ui/events/keycodes/keyboard_codes.h"
#include "ui/gfx/canvas.h"
#include "ui/gfx/color_utils.h"
#include "ui/gfx/font_list.h"
#include "ui/gfx/geometry/point_f.h"
#include "ui/gfx/geometry/rect_f.h"
#include "ui/gfx/geometry/skia_conversions.h"
#include "ui/gfx/scoped_canvas.h"
#include "ui/menus/simple_menu_model.h"
#include "ui/views/accessibility/view_accessibility.h"
#include "ui/views/bubble/bubble_border.h"
#include "ui/views/bubble/bubble_dialog_delegate_view.h"
#include "ui/views/controls/button/button.h"
#include "ui/views/controls/focus_ring.h"
#include "ui/views/controls/highlight_path_generator.h"
#include "ui/views/controls/label.h"
#include "ui/views/controls/menu/menu_runner.h"
#include "ui/views/layout/box_layout.h"
#include "ui/views/view.h"
#include "ui/views/widget/widget.h"

namespace ripple {
namespace {

constexpr int kPickerWidth = 276;
constexpr int kPadHeight = 188;
constexpr int kSwatchesPerPage = 7;
constexpr int kSwatchSize = 22;

struct CuratedSwatch {
  SkColor color;
  const char16_t* name;
};

constexpr std::array<CuratedSwatch, 14> kCuratedSwatches = {{
    {SkColorSetRGB(0xF3, 0xEC, 0xE2), u"Warm Cream"},
    {SkColorSetRGB(0xE8, 0x93, 0xBB), u"Rose"},
    {SkColorSetRGB(0x9E, 0x7E, 0xB8), u"Plum"},
    {SkColorSetRGB(0xDC, 0x64, 0x6A), u"Berry"},
    {SkColorSetRGB(0xEC, 0x86, 0x52), u"Coral"},
    {SkColorSetRGB(0xF3, 0xD2, 0x50), u"Amber"},
    {SkColorSetRGB(0x3B, 0xD9, 0x88), u"Mint"},
    {SkColorSetRGB(0x7B, 0xBA, 0xDE), u"Sky"},
    {SkColorSetRGB(0x78, 0x86, 0xB5), u"Slate Blue"},
    {SkColorSetRGB(0x5E, 0xC4, 0xC0), u"Teal"},
    {SkColorSetRGB(0x7C, 0xC9, 0x8F), u"Sage"},
    {SkColorSetRGB(0x8B, 0x7F, 0xE8), u"Indigo"},
    {SkColorSetRGB(0xD8, 0x7C, 0x9C), u"Mauve"},
    {SkColorSetRGB(0x8A, 0x9B, 0xA8), u"Slate"},
}};

SkColor ApplyIntensity(SkColor base, double intensity) {
  SkScalar hsv[3];
  SkColorToHSV(base, hsv);
  // Scale saturation softly without crushing into gray or clipping neon.
  hsv[1] = std::clamp(hsv[1] * static_cast<float>(0.35 + intensity * 0.85),
                      0.0f, 1.0f);
  return SkHSVToColor(hsv);
}

// Mode icon button (Auto / Light / Dark) drawn cleanly with Skia paths.
class AppearanceModeButton : public views::Button {
  METADATA_HEADER(AppearanceModeButton, views::Button)

 public:
  enum class Mode { kAuto, kLight, kDark };

  AppearanceModeButton(Mode mode, PressedCallback callback)
      : views::Button(std::move(callback)), mode_(mode) {
    SetFocusBehavior(FocusBehavior::ALWAYS);
    SetPreferredSize(gfx::Size(34, 28));
    const std::u16string name = mode == Mode::kAuto
                                    ? u"Auto appearance"
                                    : (mode == Mode::kLight ? u"Light appearance"
                                                            : u"Dark appearance");
    SetTooltipText(name);
    GetViewAccessibility().SetName(name);
    views::InstallRoundRectHighlightPathGenerator(this, gfx::Insets(), 8);
  }

  ui::Cursor GetCursor(const ui::MouseEvent& event) override {
    return ui::mojom::CursorType::kHand;
  }

  void SetSelected(bool selected) {
    if (selected_ == selected) {
      return;
    }
    selected_ = selected;
    SchedulePaint();
  }

  void PaintButtonContents(gfx::Canvas* canvas) override {
    const ui::ColorProvider* cp = GetColorProvider();
    if (!cp) {
      return;
    }
    const gfx::RectF bounds(GetLocalBounds());
    const bool hovered =
        GetState() == STATE_HOVERED || GetState() == STATE_PRESSED;
    if (selected_) {
      cc::PaintFlags bg;
      bg.setAntiAlias(true);
      bg.setColor(cp->GetColor(ui::kColorSysTonalContainer));
      canvas->DrawPath(
          gfx::SquircleOrRRectPath(SkRRect::MakeRectXY(
              gfx::RectFToSkRect(bounds), 8.f, 8.f)),
          bg);
    } else if (hovered) {
      cc::PaintFlags bg;
      bg.setAntiAlias(true);
      bg.setColor(cp->GetColor(kColorToolbarInkDropHover));
      canvas->DrawPath(
          gfx::SquircleOrRRectPath(SkRRect::MakeRectXY(
              gfx::RectFToSkRect(bounds), 8.f, 8.f)),
          bg);
    }

    const SkColor fg = cp->GetColor(selected_ ? ui::kColorSysOnTonalContainer
                                              : ui::kColorIconSecondary);
    const gfx::PointF c = bounds.CenterPoint();
    cc::PaintFlags icon_flags;
    icon_flags.setAntiAlias(true);
    icon_flags.setColor(fg);

    if (mode_ == Mode::kAuto) {
      // Sparkle star + tiny companion star.
      SkPathBuilder pb;
      auto add_star = [&](float cx, float cy, float r) {
        const float ir = r * 0.28f;
        pb.moveTo(cx, cy - r);
        pb.quadTo(cx + ir, cy - ir, cx + r, cy);
        pb.quadTo(cx + ir, cy + ir, cx, cy + r);
        pb.quadTo(cx - ir, cy + ir, cx - r, cy);
        pb.quadTo(cx - ir, cy - ir, cx, cy - r);
        pb.close();
      };
      add_star(c.x() - 1.5f, c.y() + 1.f, 5.5f);
      add_star(c.x() + 5.f, c.y() - 4.5f, 2.8f);
      canvas->DrawPath(pb.detach(), icon_flags);
    } else if (mode_ == Mode::kLight) {
      canvas->DrawCircle(c, 3.2f, icon_flags);
      icon_flags.setStyle(cc::PaintFlags::kStroke_Style);
      icon_flags.setStrokeWidth(1.4f);
      icon_flags.setStrokeCap(cc::PaintFlags::kRound_Cap);
      for (int i = 0; i < 8; ++i) {
        const float a = i * (std::numbers::pi_v<float> / 4.f);
        canvas->DrawLine(
            gfx::PointF(c.x() + std::cos(a) * 5.2f,
                        c.y() + std::sin(a) * 5.2f),
            gfx::PointF(c.x() + std::cos(a) * 6.8f,
                        c.y() + std::sin(a) * 6.8f),
            icon_flags);
      }
    } else {
      // Crescent moon.
      SkPathBuilder moon;
      moon.addCircle(c.x(), c.y(), 6.2f);
      SkPathBuilder cutout;
      cutout.addCircle(c.x() + 3.2f, c.y() - 2.4f, 5.0f);
      SkPath path;
      // Draw crescent using two arcs directly so no SkPathOp dependency needed.
      SkPathBuilder cres;
      cres.moveTo(c.x() + 1.2f, c.y() - 6.0f);
      cres.arcTo(SkVector{6.2f, 6.2f}, 0, SkPathBuilder::kLarge_ArcSize,
                 SkPathDirection::kCCW, SkPoint{c.x() + 5.6f, c.y() + 2.4f});
      cres.arcTo(SkVector{4.6f, 4.6f}, 0, SkPathBuilder::kSmall_ArcSize,
                 SkPathDirection::kCW, SkPoint{c.x() + 1.2f, c.y() - 6.0f});
      cres.close();
      canvas->DrawPath(cres.detach(), icon_flags);
    }
  }

 private:
  const Mode mode_;
  bool selected_ = false;
};

BEGIN_METADATA(AppearanceModeButton)
END_METADATA

// 2D dot-grid color picker pad with draggable thumb and quick +/- reset.
class DotGridColorPad : public views::View {
  METADATA_HEADER(DotGridColorPad, views::View)

 public:
  using ColorCallback = base::RepeatingCallback<void(std::optional<SkColor>)>;

  DotGridColorPad(std::optional<SkColor> initial_color,
                  double intensity,
                  ColorCallback on_preview,
                  ColorCallback on_commit = {})
      : color_(initial_color),
        intensity_(intensity),
        callback_(std::move(on_preview)),
        on_commit_(std::move(on_commit)) {
    SetPreferredSize(gfx::Size(kPickerWidth, kPadHeight));
    SetFocusBehavior(FocusBehavior::ALWAYS);
    views::FocusRing::Install(this);
    views::InstallRoundRectHighlightPathGenerator(this, gfx::Insets(), 12);
    GetViewAccessibility().SetRole(ax::mojom::Role::kSlider);
    GetViewAccessibility().SetName(u"Color picker pad");
    if (color_) {
      SyncPositionFromColor(*color_);
    }
    UpdateAccessibleValue();
  }

  void SetColorExternal(std::optional<SkColor> color) {
    color_ = color;
    if (color_) {
      SyncPositionFromColor(*color_);
    } else {
      has_thumb_ = false;
    }
    SchedulePaint();
  }

  void SetIntensity(double intensity) {
    intensity_ = intensity;
    if (has_thumb_ || color_) {
      EmitColorAtThumb();
    }
    SchedulePaint();
  }

  ui::Cursor GetCursor(const ui::MouseEvent& event) override {
    return ui::mojom::CursorType::kHand;
  }

  bool OnMousePressed(const ui::MouseEvent& event) override {
    if (!event.IsLeftMouseButton()) {
      return false;
    }
    UpdateFromPoint(event.location());
    return true;
  }

  bool OnMouseDragged(const ui::MouseEvent& event) override {
    UpdateFromPoint(event.location());
    return true;
  }

  void OnMouseReleased(const ui::MouseEvent& event) override {
    if (event.IsLeftMouseButton() && on_commit_) {
      on_commit_.Run(color_);
    }
  }

  void OnMouseCaptureLost() override {
    if (on_commit_) {
      on_commit_.Run(color_);
    }
  }

  bool OnKeyPressed(const ui::KeyEvent& event) override {
    constexpr float kStep = 0.05f;
    float dx = 0.f;
    float dy = 0.f;
    switch (event.key_code()) {
      case ui::VKEY_LEFT:
        dx = -kStep;
        break;
      case ui::VKEY_RIGHT:
        dx = kStep;
        break;
      case ui::VKEY_UP:
        dy = -kStep;
        break;
      case ui::VKEY_DOWN:
        dy = kStep;
        break;
      default:
        return false;
    }
    thumb_x_ = std::clamp(thumb_x_ + dx, 0.f, 1.f);
    thumb_y_ = std::clamp(thumb_y_ + dy, 0.f, 1.f);
    has_thumb_ = true;
    EmitColorAtThumb();
    UpdateAccessibleValue();
    SchedulePaint();
    if (on_commit_) {
      on_commit_.Run(color_);
    }
    return true;
  }

  void OnPaint(gfx::Canvas* canvas) override {
    const ui::ColorProvider* cp = GetColorProvider();
    if (!cp) {
      return;
    }
    const gfx::RectF bounds(GetLocalBounds());
    const SkPath clip_path = gfx::SquircleOrRRectPath(
        SkRRect::MakeRectXY(gfx::RectFToSkRect(bounds), 12.f, 12.f));

    gfx::ScopedCanvas scoped(canvas);
    canvas->ClipPath(clip_path, /*do_anti_alias=*/true);

    const SkColor base_bg = cp->GetColor(ui::kColorSysSurfaceContainerHigh);
    const bool is_dark = color_utils::IsDark(base_bg);
    cc::PaintFlags bg_flags;
    bg_flags.setAntiAlias(true);
    bg_flags.setColor(base_bg);
    canvas->DrawRect(bounds, bg_flags);

    if (color_) {
      // Soft ambient gradient glow anchored around the selected hue.
      const SkColor c1 = SkColorSetA(*color_, is_dark ? 0x99 : 0xB8);
      const SkColor c2 = SkColorSetA(
          color_utils::HSLShift(*color_, {0.08, 0.5, 0.5}),
          is_dark ? 0x38 : 0x55);
      const SkColor4f grad_colors[2] = {SkColor4f::FromColor(c1),
                                        SkColor4f::FromColor(c2)};
      cc::PaintFlags grad;
      grad.setAntiAlias(true);
      grad.setShader(cc::PaintShader::MakeRadialGradient(
          SkPoint::Make(thumb_x_ * width(), thumb_y_ * height()),
          std::max(width(), height()) * 0.85f, grad_colors, nullptr, 2,
          SkTileMode::kClamp));
      canvas->DrawRect(bounds, grad);
    }

    // Dot matrix grid overlay (like Arc's theme pad).
    const SkColor fg = cp->GetColor(kColorTabForegroundActiveFrameActive);
    cc::PaintFlags dot_flags;
    dot_flags.setAntiAlias(true);
    dot_flags.setColor(SkColorSetA(fg, 0x24));
    constexpr int kStep = 9;
    for (int y = kStep / 2 + 4; y < height() - 4; y += kStep) {
      for (int x = kStep / 2 + 4; x < width() - 4; x += kStep) {
        canvas->DrawCircle(gfx::PointF(x, y), 0.9f, dot_flags);
      }
    }

    // Center prompt when no custom color is active.
    if (!color_) {
      canvas->DrawStringRectWithFlags(
          u"Tap to pick a color", gfx::FontList(), SkColorSetA(fg, 0xCC),
          gfx::Rect(12, 0, width() - 24, height() - 18),
          gfx::Canvas::TEXT_ALIGN_CENTER);
    } else {
      // Draggable color thumb ring.
      const gfx::PointF thumb(
          std::clamp(thumb_x_ * width(), 12.f, width() - 12.f),
          std::clamp(thumb_y_ * height(), 12.f, height() - 12.f));
      cc::PaintFlags thumb_fill;
      thumb_fill.setAntiAlias(true);
      thumb_fill.setColor(*color_);
      canvas->DrawCircle(thumb, 8.f, thumb_fill);

      cc::PaintFlags thumb_ring;
      thumb_ring.setAntiAlias(true);
      thumb_ring.setStyle(cc::PaintFlags::kStroke_Style);
      thumb_ring.setStrokeWidth(2.f);
      thumb_ring.setColor(cp->GetColor(ui::kColorBubbleBackground));
      canvas->DrawCircle(thumb, 8.f, thumb_ring);
    }

    // Subtle hairline border.
    cc::PaintFlags border;
    border.setAntiAlias(true);
    border.setStyle(cc::PaintFlags::kStroke_Style);
    border.setStrokeWidth(1.f);
    border.setColor(SkColorSetA(fg, 0x22));
    gfx::RectF inset = bounds;
    inset.Inset(0.5f);
    canvas->DrawPath(
        gfx::SquircleOrRRectPath(
            SkRRect::MakeRectXY(gfx::RectFToSkRect(inset), 11.5f, 11.5f)),
        border);
  }

 private:
  void UpdateFromPoint(const gfx::Point& pt) {
    thumb_x_ = std::clamp(pt.x() / static_cast<float>(std::max(1, width())),
                          0.f, 1.f);
    thumb_y_ = std::clamp(
        pt.y() / static_cast<float>(std::max(1, height())), 0.f, 1.f);
    has_thumb_ = true;
    EmitColorAtThumb();
    SchedulePaint();
  }

  void EmitColorAtThumb() {
    const float hue = thumb_x_ * 360.f;
    // Top = bright/pastel, bottom = deep/rich.
    const float sat = std::clamp(0.28f + thumb_y_ * 0.62f, 0.2f, 0.95f);
    const float val = std::clamp(0.95f - thumb_y_ * 0.42f, 0.42f, 0.96f);
    const SkScalar hsv[3] = {hue, sat, val};
    color_ = ApplyIntensity(SkHSVToColor(hsv), intensity_);
    UpdateAccessibleValue();
    callback_.Run(color_);
  }

  void UpdateAccessibleValue() {
    if (!color_) {
      GetViewAccessibility().SetValue(u"Default");
      return;
    }
    const int hue_deg = static_cast<int>(std::round(thumb_x_ * 360.f));
    GetViewAccessibility().SetValue(
        u"Hue " + base::NumberToString16(hue_deg) + u"°");
  }

  void SyncPositionFromColor(SkColor c) {
    SkScalar hsv[3];
    SkColorToHSV(c, hsv);
    thumb_x_ = std::clamp(hsv[0] / 360.f, 0.02f, 0.98f);
    thumb_y_ = std::clamp((0.95f - hsv[2]) / 0.42f, 0.1f, 0.9f);
    has_thumb_ = true;
  }

  std::optional<SkColor> color_;
  double intensity_ = 0.75;
  ColorCallback callback_;
  ColorCallback on_commit_;
  float thumb_x_ = 0.5f;
  float thumb_y_ = 0.5f;
  bool has_thumb_ = false;
};

BEGIN_METADATA(DotGridColorPad)
END_METADATA

// Circular preset color swatch.
class ThemeSwatchButton : public views::Button {
  METADATA_HEADER(ThemeSwatchButton, views::Button)

 public:
  ThemeSwatchButton(SkColor color,
                    const std::u16string& name,
                    PressedCallback callback)
      : views::Button(std::move(callback)), color_(color) {
    SetFocusBehavior(FocusBehavior::ALWAYS);
    SetPreferredSize(gfx::Size(kSwatchSize, kSwatchSize));
    SetTooltipText(name);
    GetViewAccessibility().SetName(name);
    views::InstallCircleHighlightPathGenerator(this);
  }

  ui::Cursor GetCursor(const ui::MouseEvent& event) override {
    return ui::mojom::CursorType::kHand;
  }

  void SetColor(SkColor color, const std::u16string& name) {
    color_ = color;
    SetTooltipText(name);
    GetViewAccessibility().SetName(name);
    SchedulePaint();
  }

  void SetSelected(bool selected) {
    if (selected_ == selected) {
      return;
    }
    selected_ = selected;
    SchedulePaint();
  }

  SkColor color() const { return color_; }

  void PaintButtonContents(gfx::Canvas* canvas) override {
    const ui::ColorProvider* cp = GetColorProvider();
    if (!cp) {
      return;
    }
    const gfx::PointF c(width() / 2.f, height() / 2.f);
    cc::PaintFlags flags;
    flags.setAntiAlias(true);
    if (selected_) {
      flags.setStyle(cc::PaintFlags::kStroke_Style);
      flags.setStrokeWidth(1.8f);
      flags.setColor(cp->GetColor(ui::kColorIcon));
      canvas->DrawCircle(c, kSwatchSize / 2.f - 1.f, flags);
      flags.setStyle(cc::PaintFlags::kFill_Style);
    }
    flags.setColor(color_);
    const bool hovered = GetState() == STATE_HOVERED;
    canvas->DrawCircle(c, selected_ ? 6.5f : (hovered ? 8.5f : 7.5f), flags);
  }

 private:
  SkColor color_;
  bool selected_ = false;
};

BEGIN_METADATA(ThemeSwatchButton)
END_METADATA

// Circular "Default" swatch that resets the Space/Home back to browser theme.
class DefaultSwatchButton : public views::Button {
  METADATA_HEADER(DefaultSwatchButton, views::Button)

 public:
  explicit DefaultSwatchButton(PressedCallback callback)
      : views::Button(std::move(callback)) {
    SetFocusBehavior(FocusBehavior::ALWAYS);
    SetPreferredSize(gfx::Size(kSwatchSize, kSwatchSize));
    SetTooltipText(u"Default");
    GetViewAccessibility().SetName(u"Default");
    views::InstallCircleHighlightPathGenerator(this);
  }

  ui::Cursor GetCursor(const ui::MouseEvent& event) override {
    return ui::mojom::CursorType::kHand;
  }

  void SetSelected(bool selected) {
    if (selected_ == selected) {
      return;
    }
    selected_ = selected;
    SchedulePaint();
  }

  void PaintButtonContents(gfx::Canvas* canvas) override {
    const ui::ColorProvider* cp = GetColorProvider();
    if (!cp) {
      return;
    }
    const gfx::PointF c(width() / 2.f, height() / 2.f);
    cc::PaintFlags flags;
    flags.setAntiAlias(true);
    if (selected_) {
      flags.setStyle(cc::PaintFlags::kStroke_Style);
      flags.setStrokeWidth(1.8f);
      flags.setColor(cp->GetColor(ui::kColorIcon));
      canvas->DrawCircle(c, kSwatchSize / 2.f - 1.f, flags);
    }
    const bool hovered = GetState() == STATE_HOVERED;
    const float r = selected_ ? 6.0f : (hovered ? 8.0f : 7.0f);
    flags.setStyle(cc::PaintFlags::kStroke_Style);
    flags.setStrokeWidth(1.5f);
    flags.setColor(cp->GetColor(ui::kColorIconSecondary));
    canvas->DrawCircle(c, r, flags);
    const float d = r * 0.68f;
    flags.setStrokeCap(cc::PaintFlags::kRound_Cap);
    canvas->DrawLine(gfx::PointF(c.x() - d, c.y() + d),
                     gfx::PointF(c.x() + d, c.y() - d), flags);
  }

 private:
  bool selected_ = false;
};

BEGIN_METADATA(DefaultSwatchButton)
END_METADATA

// Chevron pager button (< / >) for curated swatches.
class ChevronPagerButton : public views::Button {
  METADATA_HEADER(ChevronPagerButton, views::Button)

 public:
  ChevronPagerButton(bool right, PressedCallback callback)
      : views::Button(std::move(callback)), right_(right) {
    SetFocusBehavior(FocusBehavior::ALWAYS);
    SetPreferredSize(gfx::Size(18, 22));
    GetViewAccessibility().SetName(right ? u"Next colors" : u"Previous colors");
    views::InstallRoundRectHighlightPathGenerator(this, gfx::Insets(), 6);
  }

  ui::Cursor GetCursor(const ui::MouseEvent& event) override {
    return ui::mojom::CursorType::kHand;
  }

  void PaintButtonContents(gfx::Canvas* canvas) override {
    const ui::ColorProvider* cp = GetColorProvider();
    if (!cp) {
      return;
    }
    const SkColor fg = cp->GetColor(GetState() == STATE_HOVERED
                                        ? ui::kColorIcon
                                        : ui::kColorIconSecondary);
    cc::PaintFlags flags;
    flags.setAntiAlias(true);
    flags.setStyle(cc::PaintFlags::kStroke_Style);
    flags.setStrokeWidth(1.5f);
    flags.setStrokeCap(cc::PaintFlags::kRound_Cap);
    flags.setStrokeJoin(cc::PaintFlags::kRound_Join);
    flags.setColor(fg);
    const float cx = width() / 2.f;
    const float cy = height() / 2.f;
    const float dx = right_ ? 2.5f : -2.5f;
    SkPathBuilder pb;
    pb.moveTo(cx - dx, cy - 4.f);
    pb.lineTo(cx + dx, cy);
    pb.lineTo(cx - dx, cy + 4.f);
    canvas->DrawPath(pb.detach(), flags);
  }

 private:
  const bool right_;
};

BEGIN_METADATA(ChevronPagerButton)
END_METADATA

// Sine-wave slider shared by Glass (translucency) and Noise (sidebar grain).
class WaveSlider : public views::View {
  METADATA_HEADER(WaveSlider, views::View)

 public:
  WaveSlider(double initial,
             const std::u16string& tooltip,
             base::RepeatingCallback<void(double)> on_change,
             base::RepeatingCallback<void(double)> on_commit = {})
      : value_(std::clamp(initial, 0.0, 1.0)),
        on_change_(std::move(on_change)),
        on_commit_(std::move(on_commit)) {
    SetPreferredSize(gfx::Size(160, 24));
    SetFocusBehavior(FocusBehavior::ALWAYS);
    views::FocusRing::Install(this);
    views::InstallRoundRectHighlightPathGenerator(this, gfx::Insets(), 6);
    SetTooltipText(tooltip);
    GetViewAccessibility().SetRole(ax::mojom::Role::kSlider);
    GetViewAccessibility().SetName(tooltip);
    UpdateAccessibleValue();
  }

  ui::Cursor GetCursor(const ui::MouseEvent& event) override {
    return ui::mojom::CursorType::kHand;
  }

  bool OnMousePressed(const ui::MouseEvent& event) override {
    if (!event.IsLeftMouseButton()) {
      return false;
    }
    UpdateValue(event.location().x());
    return true;
  }

  bool OnMouseDragged(const ui::MouseEvent& event) override {
    UpdateValue(event.location().x());
    return true;
  }

  void OnMouseReleased(const ui::MouseEvent& event) override {
    if (event.IsLeftMouseButton() && on_commit_) {
      on_commit_.Run(value_);
    }
  }

  void OnMouseCaptureLost() override {
    if (on_commit_) {
      on_commit_.Run(value_);
    }
  }

  bool OnKeyPressed(const ui::KeyEvent& event) override {
    constexpr double kStep = 0.05;
    double delta = 0.0;
    switch (event.key_code()) {
      case ui::VKEY_LEFT:
      case ui::VKEY_DOWN:
        delta = -kStep;
        break;
      case ui::VKEY_RIGHT:
      case ui::VKEY_UP:
        delta = kStep;
        break;
      default:
        return false;
    }
    value_ = std::clamp(value_ + delta, 0.0, 1.0);
    UpdateAccessibleValue();
    if (on_change_) {
      on_change_.Run(value_);
    }
    if (on_commit_) {
      on_commit_.Run(value_);
    }
    SchedulePaint();
    return true;
  }

  void OnPaint(gfx::Canvas* canvas) override {
    const ui::ColorProvider* cp = GetColorProvider();
    if (!cp) {
      return;
    }
    const SkColor fg = cp->GetColor(ui::kColorIcon);
    const float pad_x = 8.f;
    const float track_w = std::max(1.f, width() - 2.f * pad_x);
    const float cy = height() / 2.f;
    const float thumb_x = pad_x + static_cast<float>(value_) * track_w;
    const float thumb_y =
        cy + std::sin(static_cast<float>(value_) * 10.f *
                      std::numbers::pi_v<float>) *
                 4.5f;

    auto build_wave = [&](float max_x) -> SkPath {
      SkPathBuilder pb;
      const int steps = 48;
      for (int i = 0; i <= steps; ++i) {
        const float t = static_cast<float>(i) / steps;
        const float x = pad_x + t * track_w;
        if (x > max_x && i > 0) {
          const float prev_t = static_cast<float>(i - 1) / steps;
          const float clamped_t =
              prev_t + (t - prev_t) * ((max_x - (pad_x + prev_t * track_w)) /
                                       std::max(0.001f, (t - prev_t) * track_w));
          const float y = cy + std::sin(clamped_t * 10.f * std::numbers::pi_v<float>) * 4.5f;
          pb.lineTo(max_x, y);
          break;
        }
        const float y = cy + std::sin(t * 10.f * std::numbers::pi_v<float>) * 4.5f;
        if (i == 0) {
          pb.moveTo(x, y);
        } else {
          pb.lineTo(x, y);
        }
      }
      return pb.detach();
    };

    cc::PaintFlags track_flags;
    track_flags.setAntiAlias(true);
    track_flags.setStyle(cc::PaintFlags::kStroke_Style);
    track_flags.setStrokeWidth(2.f);
    track_flags.setStrokeCap(cc::PaintFlags::kRound_Cap);
    track_flags.setColor(SkColorSetA(fg, 0x33));
    canvas->DrawPath(build_wave(pad_x + track_w), track_flags);

    track_flags.setColor(SkColorSetA(fg, 0xCC));
    canvas->DrawPath(build_wave(thumb_x), track_flags);

    cc::PaintFlags thumb;
    thumb.setAntiAlias(true);
    thumb.setColor(fg);
    canvas->DrawCircle(gfx::PointF(thumb_x, thumb_y), 5.f, thumb);

    cc::PaintFlags ring;
    ring.setAntiAlias(true);
    ring.setStyle(cc::PaintFlags::kStroke_Style);
    ring.setStrokeWidth(1.5f);
    ring.setColor(cp->GetColor(ui::kColorBubbleBackground));
    canvas->DrawCircle(gfx::PointF(thumb_x, thumb_y), 5.5f, ring);
  }

 private:
  void UpdateAccessibleValue() {
    GetViewAccessibility().SetValue(
        base::NumberToString16(static_cast<int>(std::round(value_ * 100.0))) +
        u"%");
  }

  void UpdateValue(int x) {
    const float pad_x = 8.f;
    const float track_w = std::max(1.f, width() - 2.f * pad_x);
    value_ = std::clamp((x - pad_x) / track_w, 0.0f, 1.0f);
    UpdateAccessibleValue();
    on_change_.Run(value_);
    SchedulePaint();
  }

  double value_ = 0.35;
  base::RepeatingCallback<void(double)> on_change_;
  base::RepeatingCallback<void(double)> on_commit_;
};

BEGIN_METADATA(WaveSlider)
END_METADATA

// Disclosure row that shows or hides the Advanced (Glass / Noise) controls.
class AdvancedToggleButton : public views::Button {
  METADATA_HEADER(AdvancedToggleButton, views::Button)

 public:
  explicit AdvancedToggleButton(PressedCallback callback)
      : views::Button(std::move(callback)) {
    SetFocusBehavior(FocusBehavior::ALWAYS);
    GetViewAccessibility().SetName(u"Advanced");
    views::InstallRoundRectHighlightPathGenerator(this, gfx::Insets(), 8);
    views::FocusRing::Install(this);
    auto* layout = SetLayoutManager(std::make_unique<views::BoxLayout>(
        views::BoxLayout::Orientation::kHorizontal, gfx::Insets::VH(4, 6), 6));
    layout->set_cross_axis_alignment(
        views::BoxLayout::CrossAxisAlignment::kCenter);
    label_ = AddChildView(std::make_unique<views::Label>());
    label_->SetFontList(gfx::FontList().DeriveWithSizeDelta(-1));
    label_->SetHorizontalAlignment(gfx::ALIGN_LEFT);
    label_->SetCanProcessEventsWithinSubtree(false);
    SetExpanded(false);
  }

  void SetExpanded(bool expanded) {
    label_->SetText(expanded ? u"Advanced  \u25BE" : u"Advanced  \u25B8");
    if (expanded) {
      GetViewAccessibility().SetIsExpanded();
    } else {
      GetViewAccessibility().SetIsCollapsed();
    }
  }

  ui::Cursor GetCursor(const ui::MouseEvent& event) override {
    return ui::mojom::CursorType::kHand;
  }

  void OnThemeChanged() override {
    views::Button::OnThemeChanged();
    if (const ui::ColorProvider* cp = GetColorProvider()) {
      label_->SetEnabledColor(cp->GetColor(ui::kColorIconSecondary));
    }
  }

 private:
  raw_ptr<views::Label> label_ = nullptr;
};

BEGIN_METADATA(AdvancedToggleButton)
END_METADATA

class RippleThemePickerContent : public views::View {
  METADATA_HEADER(RippleThemePickerContent, views::View)

 public:
  RippleThemePickerContent(
      BrowserWindowInterface* browser,
      std::optional<SkColor> initial_color,
      base::RepeatingCallback<void(std::optional<SkColor>)> on_color_changed,
      base::RepeatingCallback<void(std::optional<SkColor>)> on_color_committed)
      : browser_(browser),
        color_(initial_color),
        on_color_changed_(std::move(on_color_changed)),
        on_color_committed_(std::move(on_color_committed)) {
    PrefService* prefs = browser_->GetProfile()->GetPrefs();
    translucency_ = prefs->GetDouble(kThemeTranslucencyPref);
    intensity_ = prefs->GetDouble(kThemeIntensityPref);
    noise_ = prefs->GetDouble(kThemeNoisePref);
    // Noise is the only sidebar pattern offered now.
    if (prefs->GetString(kThemePatternPref) != "noise") {
      prefs->SetString(kThemePatternPref, "noise");
    }

    auto* layout = SetLayoutManager(std::make_unique<views::BoxLayout>(
        views::BoxLayout::Orientation::kVertical, gfx::Insets(4), 10));
    layout->set_cross_axis_alignment(
        views::BoxLayout::CrossAxisAlignment::kStretch);

    // 1. Appearance Mode segmented bar (Auto / Light / Dark).
    auto* mode_bar = AddChildView(std::make_unique<views::View>());
    auto* mode_layout =
        mode_bar->SetLayoutManager(std::make_unique<views::BoxLayout>(
            views::BoxLayout::Orientation::kHorizontal, gfx::Insets(2), 4));
    mode_layout->set_main_axis_alignment(
        views::BoxLayout::MainAxisAlignment::kCenter);

    auto add_mode = [&](AppearanceModeButton::Mode mode,
                        ThemeService::BrowserColorScheme scheme) {
      return mode_bar->AddChildView(std::make_unique<AppearanceModeButton>(
          mode,
          base::BindRepeating(&RippleThemePickerContent::SetColorScheme,
                              base::Unretained(this), scheme)));
    };
    auto_btn_ = add_mode(AppearanceModeButton::Mode::kAuto,
                         ThemeService::BrowserColorScheme::kSystem);
    light_btn_ = add_mode(AppearanceModeButton::Mode::kLight,
                          ThemeService::BrowserColorScheme::kLight);
    dark_btn_ = add_mode(AppearanceModeButton::Mode::kDark,
                         ThemeService::BrowserColorScheme::kDark);
    SyncModeButtons();

    // 2. 2D dot-grid color picker pad.
    pad_ = AddChildView(std::make_unique<DotGridColorPad>(
        color_, intensity_,
        base::BindRepeating(&RippleThemePickerContent::OnPadColorPreview,
                            base::Unretained(this)),
        base::BindRepeating(&RippleThemePickerContent::OnPadColorCommit,
                            base::Unretained(this))));

    // 3. Preset swatches row (Default < [7 swatches] >).
    auto* swatch_row = AddChildView(std::make_unique<views::View>());
    auto* swatch_layout =
        swatch_row->SetLayoutManager(std::make_unique<views::BoxLayout>(
            views::BoxLayout::Orientation::kHorizontal, gfx::Insets(), 5));
    swatch_layout->set_cross_axis_alignment(
        views::BoxLayout::CrossAxisAlignment::kCenter);
    swatch_layout->set_main_axis_alignment(
        views::BoxLayout::MainAxisAlignment::kCenter);

    default_swatch_ =
        swatch_row->AddChildView(std::make_unique<DefaultSwatchButton>(
            base::BindRepeating(&RippleThemePickerContent::OnDefaultSwatchPressed,
                                base::Unretained(this))));
    swatch_row->AddChildView(std::make_unique<ChevronPagerButton>(
        false, base::BindRepeating(&RippleThemePickerContent::StepSwatchPage,
                                   base::Unretained(this), -1)));
    for (int i = 0; i < kSwatchesPerPage; ++i) {
      swatch_buttons_.push_back(
          swatch_row->AddChildView(std::make_unique<ThemeSwatchButton>(
              kCuratedSwatches[i].color, kCuratedSwatches[i].name,
              base::BindRepeating(&RippleThemePickerContent::OnSwatchPressed,
                                  base::Unretained(this), i))));
    }
    swatch_row->AddChildView(std::make_unique<ChevronPagerButton>(
        true, base::BindRepeating(&RippleThemePickerContent::StepSwatchPage,
                                  base::Unretained(this), 1)));
    RefreshSwatches();

    // 4. Advanced (collapsed by default): Glass & Noise wave sliders.
    advanced_toggle_ = AddChildView(std::make_unique<AdvancedToggleButton>(
        base::BindRepeating(&RippleThemePickerContent::ToggleAdvanced,
                            base::Unretained(this))));
    auto* controls = AddChildView(std::make_unique<views::View>());
    controls->SetLayoutManager(std::make_unique<views::BoxLayout>(
        views::BoxLayout::Orientation::kVertical,
        gfx::Insets::TLBR(0, 4, 0, 4), 8));
    controls->SetVisible(false);
    advanced_controls_ = controls;

    {
      auto* row = controls->AddChildView(std::make_unique<views::View>());
      auto* row_layout =
          row->SetLayoutManager(std::make_unique<views::BoxLayout>(
              views::BoxLayout::Orientation::kHorizontal, gfx::Insets(), 10));
      row_layout->set_cross_axis_alignment(
          views::BoxLayout::CrossAxisAlignment::kCenter);

      auto* label = row->AddChildView(std::make_unique<views::Label>(u"Glass"));
      label->SetFontList(gfx::FontList().DeriveWithSizeDelta(-1));
      label->SetHorizontalAlignment(gfx::ALIGN_LEFT);
      label->SetPreferredSize(gfx::Size(64, 24));
      glass_label_ = label;

      auto* slider = row->AddChildView(std::make_unique<WaveSlider>(
          translucency_, u"Window translucency",
          base::BindRepeating(&RippleThemePickerContent::OnTranslucencyChanged,
                              base::Unretained(this)),
          base::BindRepeating(&RippleThemePickerContent::OnTranslucencyCommit,
                              base::Unretained(this))));
      row_layout->SetFlexForView(slider, 1);
    }

    {
      auto* row = controls->AddChildView(std::make_unique<views::View>());
      auto* row_layout =
          row->SetLayoutManager(std::make_unique<views::BoxLayout>(
              views::BoxLayout::Orientation::kHorizontal, gfx::Insets(), 10));
      row_layout->set_cross_axis_alignment(
          views::BoxLayout::CrossAxisAlignment::kCenter);

      auto* label = row->AddChildView(std::make_unique<views::Label>(u"Noise"));
      label->SetFontList(gfx::FontList().DeriveWithSizeDelta(-1));
      label->SetHorizontalAlignment(gfx::ALIGN_LEFT);
      label->SetPreferredSize(gfx::Size(64, 24));
      noise_label_ = label;

      auto* slider = row->AddChildView(std::make_unique<WaveSlider>(
          noise_, u"Sidebar pattern intensity",
          base::BindRepeating(&RippleThemePickerContent::OnNoiseChanged,
                              base::Unretained(this)),
          base::BindRepeating(&RippleThemePickerContent::OnNoiseCommit,
                              base::Unretained(this))));
      row_layout->SetFlexForView(slider, 1);
    }
  }

  ~RippleThemePickerContent() override {
    CommitColorIfDirty();
    CommitTranslucencyIfDirty();
    CommitNoiseIfDirty();
  }

  void OnThemeChanged() override {
    views::View::OnThemeChanged();
    if (const ui::ColorProvider* cp = GetColorProvider()) {
      const SkColor muted = cp->GetColor(ui::kColorIconSecondary);
      if (glass_label_) {
        glass_label_->SetEnabledColor(muted);
      }
      if (noise_label_) {
        noise_label_->SetEnabledColor(muted);
      }
    }
  }

 private:
  void SetColorScheme(ThemeService::BrowserColorScheme scheme) {
    if (ThemeService* ts =
            ThemeServiceFactory::GetForProfile(browser_->GetProfile())) {
      ts->SetBrowserColorScheme(scheme);
    }
    SyncModeButtons();
  }

  void SyncModeButtons() {
    ThemeService* ts =
        ThemeServiceFactory::GetForProfile(browser_->GetProfile());
    const auto scheme = ts ? ts->GetBrowserColorScheme()
                           : ThemeService::BrowserColorScheme::kSystem;
    auto_btn_->SetSelected(scheme == ThemeService::BrowserColorScheme::kSystem);
    light_btn_->SetSelected(scheme == ThemeService::BrowserColorScheme::kLight);
    dark_btn_->SetSelected(scheme == ThemeService::BrowserColorScheme::kDark);
  }

  void OnPadColorPreview(std::optional<SkColor> color) {
    color_ = color;
    color_dirty_ = true;
    RefreshSwatches();
    on_color_changed_.Run(color_);
  }

  void OnPadColorCommit(std::optional<SkColor> color) {
    color_ = color;
    CommitColorIfDirty();
  }

  void OnDefaultSwatchPressed() {
    color_.reset();
    color_dirty_ = true;
    pad_->SetColorExternal(std::nullopt);
    RefreshSwatches();
    on_color_changed_.Run(std::nullopt);
    CommitColorIfDirty();
  }

  void OnSwatchPressed(int slot) {
    const size_t idx =
        (swatch_page_ * kSwatchesPerPage + slot) % kCuratedSwatches.size();
    color_ = ApplyIntensity(kCuratedSwatches[idx].color, intensity_);
    color_dirty_ = true;
    pad_->SetColorExternal(color_);
    RefreshSwatches();
    on_color_changed_.Run(color_);
    CommitColorIfDirty();
  }

  void CommitColorIfDirty() {
    if (!color_dirty_) {
      return;
    }
    color_dirty_ = false;
    if (on_color_committed_) {
      on_color_committed_.Run(color_);
    }
  }

  void StepSwatchPage(int delta) {
    const int pages =
        static_cast<int>(kCuratedSwatches.size() / kSwatchesPerPage);
    swatch_page_ = ((swatch_page_ + delta) % pages + pages) % pages;
    RefreshSwatches();
  }

  void RefreshSwatches() {
    if (default_swatch_) {
      default_swatch_->SetSelected(!color_.has_value());
    }
    for (int i = 0; i < kSwatchesPerPage; ++i) {
      const size_t idx =
          (swatch_page_ * kSwatchesPerPage + i) % kCuratedSwatches.size();
      const SkColor c = ApplyIntensity(kCuratedSwatches[idx].color, intensity_);
      swatch_buttons_[i]->SetColor(c, kCuratedSwatches[idx].name);
      swatch_buttons_[i]->SetSelected(color_ && *color_ == c);
    }
  }

  void OnTranslucencyChanged(double value) {
    translucency_ = value;
    translucency_dirty_ = true;
  }

  void OnTranslucencyCommit(double value) {
    translucency_ = value;
    translucency_dirty_ = true;
    CommitTranslucencyIfDirty();
  }

  void CommitTranslucencyIfDirty() {
    if (!translucency_dirty_) {
      return;
    }
    translucency_dirty_ = false;
    if (browser_ && browser_->GetProfile() && browser_->GetProfile()->GetPrefs()) {
      browser_->GetProfile()->GetPrefs()->SetDouble(kThemeTranslucencyPref,
                                                    translucency_);
    }
  }

  void OnNoiseChanged(double value) {
    noise_ = value;
    noise_dirty_ = true;
  }

  void OnNoiseCommit(double value) {
    noise_ = value;
    noise_dirty_ = true;
    CommitNoiseIfDirty();
  }

  void CommitNoiseIfDirty() {
    if (!noise_dirty_) {
      return;
    }
    noise_dirty_ = false;
    if (browser_ && browser_->GetProfile() && browser_->GetProfile()->GetPrefs()) {
      browser_->GetProfile()->GetPrefs()->SetDouble(kThemeNoisePref, noise_);
    }
  }

  void ToggleAdvanced() {
    const bool expanded = !advanced_controls_->GetVisible();
    advanced_controls_->SetVisible(expanded);
    advanced_toggle_->SetExpanded(expanded);
    PreferredSizeChanged();  // The bubble is autosized, so it grows/shrinks.
  }

  const raw_ptr<BrowserWindowInterface> browser_;
  std::optional<SkColor> color_;
  bool color_dirty_ = false;
  double translucency_ = 0.0;
  bool translucency_dirty_ = false;
  double intensity_ = 0.75;
  double noise_ = 0.10;
  bool noise_dirty_ = false;
  int swatch_page_ = 0;
  base::RepeatingCallback<void(std::optional<SkColor>)> on_color_changed_;
  base::RepeatingCallback<void(std::optional<SkColor>)> on_color_committed_;

  raw_ptr<AppearanceModeButton> auto_btn_ = nullptr;
  raw_ptr<AppearanceModeButton> light_btn_ = nullptr;
  raw_ptr<AppearanceModeButton> dark_btn_ = nullptr;
  raw_ptr<DotGridColorPad> pad_ = nullptr;
  raw_ptr<DefaultSwatchButton> default_swatch_ = nullptr;
  std::vector<raw_ptr<ThemeSwatchButton>> swatch_buttons_;
  raw_ptr<views::Label> glass_label_ = nullptr;
  raw_ptr<views::Label> noise_label_ = nullptr;
  raw_ptr<AdvancedToggleButton> advanced_toggle_ = nullptr;
  raw_ptr<views::View> advanced_controls_ = nullptr;
};

BEGIN_METADATA(RippleThemePickerContent)
END_METADATA

}  // namespace

views::Widget* ShowThemePickerPopover(
    views::View* anchor,
    BrowserWindowInterface* browser,
    std::optional<SkColor> initial_color,
    base::RepeatingCallback<void(std::optional<SkColor>)> on_color_changed,
    base::RepeatingCallback<void(std::optional<SkColor>)> on_color_committed) {
  if (!anchor || !browser) {
    return nullptr;
  }
  // Autosized so opening/closing the Advanced section resizes the bubble.
  auto delegate = std::make_unique<views::BubbleDialogDelegate>(
      anchor, views::BubbleBorder::LEFT_CENTER,
      views::BubbleBorder::DIALOG_SHADOW, /*autosize=*/true);
  delegate->SetButtons(static_cast<int>(ui::mojom::DialogButton::kNone));
  delegate->set_margins(gfx::Insets(8));
  delegate->set_corner_radius(14);
  delegate->SetContentsView(std::make_unique<RippleThemePickerContent>(
      browser, initial_color, std::move(on_color_changed),
      std::move(on_color_committed)));
  views::Widget* widget = views::BubbleDialogDelegate::CreateBubbleDeprecated(
      std::move(delegate), views::Widget::InitParams::NATIVE_WIDGET_OWNS_WIDGET);
  widget->Show();
  return widget;
}

}  // namespace ripple
