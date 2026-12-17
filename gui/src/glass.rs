//! Liquid-glass surface primitives, smooth radial mesh backdrop, custom vector icons,
//! and tactile interactive controls.

use eframe::egui::{self, Color32, Pos2, Rect, Rounding, Sense, Shape, Stroke, Vec2};

use crate::theme::{lerp_color, with_alpha, ThemeTokens};

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum GlassLevel {
    Recessed,
    Base,
    Elevated,
}

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum IconKind {
    Search,
    Play,
    Pause,
    Next,
    Prev,
    Stop,
    Queue,
    Dsp,
    Settings,
    Close,
    Waveform,
    Volume(u8),
    Radio,
    Cached,
    Check,
    Alert,
    Info,
}

/// Ultra-fine tileable satin grain texture for subtle physical materiality.
pub struct SurfaceGrain {
    texture: egui::TextureHandle,
}

impl SurfaceGrain {
    pub fn new(ctx: &egui::Context) -> Self {
        let size = 128usize;
        let mut pixels = Vec::with_capacity(size * size);
        let mut seed: u32 = 0x6D2B_79F5;

        for _ in 0..(size * size) {
            seed ^= seed << 13;
            seed ^= seed >> 17;
            seed ^= seed << 5;
            let n = ((seed & 0xFF) as f32 / 255.0) - 0.5;
            let lum = (128.0 + n * 48.0).clamp(0.0, 255.0) as u8;
            let alpha = (n.abs() * 140.0) as u8;
            pixels.push(Color32::from_rgba_unmultiplied(lum, lum, lum, alpha));
        }

        let image = egui::ColorImage {
            size: [size, size],
            pixels,
        };
        let texture = ctx.load_texture(
            "litemusic_surface_grain",
            image,
            egui::TextureOptions {
                magnification: egui::TextureFilter::Linear,
                minification: egui::TextureFilter::Linear,
                wrap_mode: egui::TextureWrapMode::Repeat,
                mipmap_mode: None,
            },
        );
        Self { texture }
    }

    pub fn paint(&self, painter: &egui::Painter, rect: Rect, alpha: u8) {
        if alpha == 0 {
            return;
        }
        let uv = Rect::from_min_max(
            Pos2::ZERO,
            Pos2::new(rect.width() / 128.0, rect.height() / 128.0),
        );
        painter.image(
            self.texture.id(),
            rect,
            uv,
            Color32::from_rgba_unmultiplied(255, 255, 255, alpha),
        );
    }
}

/// Paint a silky multi-vertex radial gradient backdrop with zero circular banding.
pub fn paint_backdrop(
    painter: &egui::Painter,
    rect: Rect,
    theme: &ThemeTokens,
    grain: Option<&SurfaceGrain>,
    artwork_tint: Option<Color32>,
    native_glass: bool,
) {
    let cols = 14usize;
    let rows = 10usize;

    // Native vibrancy already blurs the desktop. A flat, very light tint
    // keeps it clean; the blotchy radial wash looks dirty over real blur.
    if native_glass {
        // Milky white glass reads bright over the wallpaper, like the
        // reference art, instead of darkening it.
        let top = if theme.dark {
            with_alpha(theme.bg_top, 40)
        } else {
            with_alpha(Color32::from_rgb(255, 255, 255), 68)
        };
        let bottom = if theme.dark {
            with_alpha(theme.bg_bottom, 52)
        } else {
            with_alpha(Color32::from_rgb(240, 242, 250), 78)
        };
        let mut mesh = egui::epaint::Mesh::default();
        mesh.colored_vertex(rect.left_top(), top);
        mesh.colored_vertex(rect.right_top(), top);
        mesh.colored_vertex(rect.left_bottom(), bottom);
        mesh.colored_vertex(rect.right_bottom(), bottom);
        mesh.add_triangle(0, 1, 3);
        mesh.add_triangle(0, 3, 2);
        painter.add(Shape::mesh(mesh));

        return;
    }

    // Without native blur the backdrop must be almost opaque. A see-through
    // pane over other apps looks dirty and hurts text contrast, mostly in
    // light mode.
    let tint_alpha = |alpha: u8| -> u8 {
        alpha.saturating_add(150)
    };
    let top_col = with_alpha(theme.bg_top, tint_alpha(if theme.dark { 38 } else { 62 }));
    let bottom_col = with_alpha(theme.bg_bottom, tint_alpha(if theme.dark { 46 } else { 76 }));
    let ambient_col = with_alpha(theme.bg_ambient, tint_alpha(if theme.dark { 26 } else { 42 }));

    let wash_color = artwork_tint
        .map(|c| {
            let mixed = lerp_color(theme.bg_ambient, c, if theme.dark { 0.55 } else { 0.32 });
            with_alpha(mixed, tint_alpha(if theme.dark { 32 } else { 48 }))
        })
        .unwrap_or(ambient_col);

    let mut mesh = egui::epaint::Mesh::default();

    for r in 0..=rows {
        let v = r as f32 / rows as f32;
        let y = rect.top() + rect.height() * v;
        let base = lerp_color(top_col, bottom_col, v);

        for c in 0..=cols {
            let u = c as f32 / cols as f32;
            let x = rect.left() + rect.width() * u;

            // Smooth Gaussian-like radial light pool around upper-left hero area
            let dx1 = (u - 0.24) * 1.15;
            let dy1 = (v - 0.24) * 1.25;
            let d1 = dx1 * dx1 + dy1 * dy1;
            let glow1 = (-d1 * 3.2).exp() * if theme.dark { 0.42 } else { 0.30 };

            // Gentle counterbalance glow around lower-right
            let dx2 = (u - 0.84) * 1.2;
            let dy2 = (v - 0.80) * 1.2;
            let d2 = dx2 * dx2 + dy2 * dy2;
            let glow2 = (-d2 * 4.0).exp() * if theme.dark { 0.16 } else { 0.12 };

            let col = lerp_color(base, wash_color, glow1);
            let col = lerp_color(col, theme.accent, glow2);
            mesh.colored_vertex(Pos2::new(x, y), col);
        }
    }

    let stride = (cols + 1) as u32;
    for r in 0..rows as u32 {
        for c in 0..cols as u32 {
            let i0 = r * stride + c;
            let i1 = i0 + 1;
            let i2 = i0 + stride;
            let i3 = i2 + 1;
            mesh.add_triangle(i0, i1, i3);
            mesh.add_triangle(i0, i3, i2);
        }
    }

    painter.add(Shape::mesh(mesh));
    if !native_glass {
        if let Some(grain) = grain {
            grain.paint(painter, rect, theme.grain_alpha);
        }
    }
}

/// Build the layered liquid-glass vector shapes for a rectangle.
pub fn build_glass_shapes(
    rect: Rect,
    rounding: f32,
    level: GlassLevel,
    theme: &ThemeTokens,
    highlighted: bool,
) -> Vec<Shape> {
    let mut shapes = Vec::with_capacity(5);
    let r = Rounding::same(rounding);

    // 0. Soft accent halo behind the active panel, like light through ice.
    if highlighted {
        shapes.push(Shape::rect_filled(
            rect.expand(2.0),
            Rounding::same(rounding + 2.0),
            with_alpha(theme.accent, 18),
        ));
    }

    // 1. Two-layer depth shadow: a wide ambient bloom and a tight contact
    // line. The pair reads as a thicker pane than one flat shadow.
    if level != GlassLevel::Recessed {
        let (spread, drop, ambient): (f32, f32, u8) = match level {
            GlassLevel::Elevated => (6.0, 6.0, 58),
            GlassLevel::Base => (3.5, 4.0, 44),
            GlassLevel::Recessed => (0.0, 0.0, 0),
        };
        shapes.push(Shape::rect_filled(
            rect.translate(Vec2::new(0.0, drop)).expand(spread),
            Rounding::same(rounding + spread),
            with_alpha(theme.shadow, ambient),
        ));
        shapes.push(Shape::rect_filled(
            rect.translate(Vec2::new(0.0, 2.0)).expand(1.0),
            Rounding::same(rounding + 1.0),
            with_alpha(theme.shadow, theme.shadow.a() * 2 / 3),
        ));
    }

    // 2. Frosted translucent body, nudged a little toward white so every
    // palette reads as clear tinted glass rather than flat paint.
    let raw = match level {
        GlassLevel::Recessed => theme.glass_recessed,
        GlassLevel::Base => theme.glass_base,
        GlassLevel::Elevated => theme.glass_elevated,
    };
    let tinted = lerp_color(
        Color32::from_rgb(raw.r(), raw.g(), raw.b()),
        Color32::WHITE,
        if theme.dark { 0.06 } else { 0.10 },
    );
    let fill = with_alpha(tinted, raw.a());
    shapes.push(Shape::rect_filled(rect, r, fill));

    // 3. Top frost sheen: thin strips that fade to clear for a soft falloff.
    let inset_x = rounding.clamp(6.0, 16.0);
    let sheen_h = (rect.height() * 0.34).clamp(16.0, 64.0);
    if rect.width() > inset_x * 2.0 + 8.0 && rect.height() > sheen_h + 6.0 {
        let strips = 4usize;
        let strip_h = sheen_h / strips as f32;
        for i in 0..strips {
            let f = 1.0 - (i as f32 / strips as f32);
            let alpha = (theme.glass_sheen_top.a() as f32 * 0.72 * f * f) as u8;
            if alpha == 0 {
                continue;
            }
            let top = rect.top() + 1.0 + i as f32 * strip_h;
            let strip = Rect::from_min_max(
                Pos2::new(rect.left() + inset_x, top),
                Pos2::new(rect.right() - inset_x, top + strip_h + 0.5),
            );
            shapes.push(Shape::rect_filled(
                strip.intersect(rect),
                Rounding::ZERO,
                with_alpha(theme.glass_sheen_top, alpha),
            ));
        }
    }

    // 4. Crisp outer border
    let border_color = if highlighted {
        theme.accent_border
    } else if level == GlassLevel::Elevated {
        theme.border_strong
    } else {
        theme.border
    };
    shapes.push(Shape::rect_stroke(rect, r, Stroke::new(1.2_f32, border_color)));
    // Inner glass edge: a faint second line gives the pane its thickness.
    if rect.width() > 12.0 && rect.height() > 12.0 {
        shapes.push(Shape::rect_stroke(
            rect.shrink(1.8),
            Rounding::same((rounding - 1.8).max(2.0)),
            Stroke::new(1.0_f32, with_alpha(Color32::WHITE, 26)),
        ));
    }
    // Top inner shadow under the rim: the frosted edge catches the light.
    if rect.width() > 20.0 && rect.height() > 18.0 {
        let rim_inset = (rounding + 6.0).min(rect.width() * 0.3);
        shapes.push(Shape::line_segment(
            [
                Pos2::new(rect.left() + rim_inset, rect.top() + 2.6),
                Pos2::new(rect.right() - rim_inset, rect.top() + 2.6),
            ],
            Stroke::new(1.0_f32, with_alpha(theme.shadow, 46)),
        ));
    }

    // 5. Refractive top specular rim highlight (cleanly inset inside corner curves)
    let rim_inset = (rounding + 4.0).min(rect.width() * 0.35);
    if rect.width() > rim_inset * 2.0 + 8.0 {
        let y = rect.top() + 1.0;
        let rim = if highlighted {
            lerp_color(theme.rim_highlight, theme.accent, 0.40)
        } else {
            theme.rim_highlight
        };
        shapes.push(Shape::line_segment(
            [Pos2::new(rect.left() + rim_inset, y), Pos2::new(rect.right() - rim_inset, y)],
            Stroke::new(1.0_f32, rim),
        ));
    }

    shapes
}

/// Paint a layered liquid-glass panel directly onto the given painter.
pub fn paint_glass_panel(
    painter: &egui::Painter,
    rect: Rect,
    rounding: f32,
    level: GlassLevel,
    theme: &ThemeTokens,
    highlighted: bool,
) {
    let shapes = build_glass_shapes(rect, rounding, level, theme, highlighted);
    painter.add(Shape::Vec(shapes));
}

/// Render UI contents on top of an auto-sized liquid-glass panel.
/// Reserves a paint slot BEFORE rendering children so the glass always stays behind text & controls.
pub fn glass_frame<R>(
    ui: &mut egui::Ui,
    rounding: f32,
    padding: Vec2,
    level: GlassLevel,
    theme: &ThemeTokens,
    highlighted: bool,
    add_contents: impl FnOnce(&mut egui::Ui) -> R,
) -> R {
    let bg_slot = ui.painter().add(Shape::Noop);
    let frame = egui::Frame::none().inner_margin(egui::Margin::symmetric(padding.x, padding.y));
    let mut prepared = frame.begin(ui);
    let inner = add_contents(&mut prepared.content_ui);
    let rect = prepared.content_ui.min_rect().expand2(padding);
    let shapes = build_glass_shapes(rect, rounding, level, theme, highlighted);
    ui.painter().set(bg_slot, Shape::Vec(shapes));
    prepared.end(ui);
    inner
}

/// Draw crisp geometric vector icons using `egui::Painter`.
pub fn paint_icon(painter: &egui::Painter, center: Pos2, size: f32, kind: IconKind, color: Color32) {
    let r = size * 0.5;
    let stroke_w = (size * 0.115).clamp(1.3, 2.2);
    let stroke = Stroke::new(stroke_w, color);

    match kind {
        IconKind::Search => {
            let lens_center = center + Vec2::new(-r * 0.16, -r * 0.16);
            let lens_r = r * 0.48;
            painter.circle_stroke(lens_center, lens_r, stroke);
            let handle_start = lens_center + Vec2::new(lens_r * 0.72, lens_r * 0.72);
            let handle_end = center + Vec2::new(r * 0.78, r * 0.78);
            painter.line_segment([handle_start, handle_end], stroke);
        }
        IconKind::Play => {
            let pts = vec![
                Pos2::new(center.x - r * 0.34, center.y - r * 0.54),
                Pos2::new(center.x + r * 0.56, center.y),
                Pos2::new(center.x - r * 0.34, center.y + r * 0.54),
            ];
            painter.add(Shape::convex_polygon(pts, color, Stroke::NONE));
        }
        IconKind::Pause => {
            let bar_w = r * 0.28;
            let bar_h = r * 1.04;
            let gap = r * 0.22;
            let left = Rect::from_center_size(
                center + Vec2::new(-gap - bar_w * 0.5, 0.0),
                Vec2::new(bar_w, bar_h),
            );
            let right = Rect::from_center_size(
                center + Vec2::new(gap + bar_w * 0.5, 0.0),
                Vec2::new(bar_w, bar_h),
            );
            painter.rect_filled(left, Rounding::same(bar_w * 0.4), color);
            painter.rect_filled(right, Rounding::same(bar_w * 0.4), color);
        }
        IconKind::Next => {
            let pts = vec![
                Pos2::new(center.x - r * 0.52, center.y - r * 0.48),
                Pos2::new(center.x + r * 0.24, center.y),
                Pos2::new(center.x - r * 0.52, center.y + r * 0.48),
            ];
            painter.add(Shape::convex_polygon(pts, color, Stroke::NONE));
            let bar = Rect::from_center_size(
                center + Vec2::new(r * 0.44, 0.0),
                Vec2::new(r * 0.2, r * 0.94),
            );
            painter.rect_filled(bar, Rounding::same(1.5), color);
        }
        IconKind::Prev => {
            let pts = vec![
                Pos2::new(center.x + r * 0.52, center.y - r * 0.48),
                Pos2::new(center.x - r * 0.24, center.y),
                Pos2::new(center.x + r * 0.52, center.y + r * 0.48),
            ];
            painter.add(Shape::convex_polygon(pts, color, Stroke::NONE));
            let bar = Rect::from_center_size(
                center + Vec2::new(-r * 0.44, 0.0),
                Vec2::new(r * 0.2, r * 0.94),
            );
            painter.rect_filled(bar, Rounding::same(1.5), color);
        }
        IconKind::Stop => {
            let box_rect = Rect::from_center_size(center, Vec2::splat(r * 0.86));
            painter.rect_filled(box_rect, Rounding::same(2.5), color);
        }
        IconKind::Queue => {
            for (i, w_scale) in [1.0_f32, 0.86, 0.64].iter().enumerate() {
                let y = center.y + (i as f32 - 1.0) * r * 0.46;
                let left = center.x - r * 0.66;
                let right = left + r * 1.32 * w_scale;
                painter.line_segment([Pos2::new(left, y), Pos2::new(right, y)], stroke);
            }
            painter.circle_filled(
                Pos2::new(center.x + r * 0.56, center.y + r * 0.46),
                r * 0.16,
                color,
            );
        }
        IconKind::Dsp => {
            let xs = [-r * 0.48, 0.0, r * 0.48];
            let knobs = [-r * 0.22, r * 0.26, -r * 0.08];
            for (x, ky) in xs.into_iter().zip(knobs.into_iter()) {
                painter.line_segment(
                    [
                        Pos2::new(center.x + x, center.y - r * 0.65),
                        Pos2::new(center.x + x, center.y + r * 0.65),
                    ],
                    Stroke::new(stroke_w * 0.85, with_alpha(color, 160)),
                );
                painter.circle_filled(Pos2::new(center.x + x, center.y + ky), r * 0.2, color);
            }
        }
        IconKind::Settings => {
            painter.circle_stroke(center, r * 0.46, stroke);
            painter.circle_filled(center, r * 0.15, color);
            for i in 0..6 {
                let a = (i as f32) * std::f32::consts::TAU / 6.0;
                let p1 = center + Vec2::new(a.cos(), a.sin()) * (r * 0.52);
                let p2 = center + Vec2::new(a.cos(), a.sin()) * (r * 0.76);
                painter.line_segment([p1, p2], stroke);
            }
        }
        IconKind::Close => {
            let d = r * 0.48;
            painter.line_segment(
                [center + Vec2::new(-d, -d), center + Vec2::new(d, d)],
                stroke,
            );
            painter.line_segment(
                [center + Vec2::new(d, -d), center + Vec2::new(-d, d)],
                stroke,
            );
        }
        IconKind::Waveform => {
            let bars = [0.38_f32, 0.78, 1.0, 0.62, 0.42];
            let count = bars.len() as f32;
            let step = (r * 1.45) / (count - 1.0);
            let start_x = center.x - r * 0.72;
            for (i, h) in bars.iter().enumerate() {
                let x = start_x + i as f32 * step;
                let half_h = r * 0.68 * h;
                painter.line_segment(
                    [Pos2::new(x, center.y - half_h), Pos2::new(x, center.y + half_h)],
                    Stroke::new(stroke_w * 1.05, color),
                );
            }
        }
        IconKind::Volume(level) => {
            let cone = vec![
                Pos2::new(center.x - r * 0.65, center.y - r * 0.22),
                Pos2::new(center.x - r * 0.34, center.y - r * 0.22),
                Pos2::new(center.x + r * 0.02, center.y - r * 0.54),
                Pos2::new(center.x + r * 0.02, center.y + r * 0.54),
                Pos2::new(center.x - r * 0.34, center.y + r * 0.22),
                Pos2::new(center.x - r * 0.65, center.y + r * 0.22),
            ];
            painter.add(Shape::convex_polygon(cone, color, Stroke::NONE));

            if level == 0 {
                let d = r * 0.24;
                let x_c = center + Vec2::new(r * 0.45, 0.0);
                painter.line_segment([x_c + Vec2::new(-d, -d), x_c + Vec2::new(d, d)], stroke);
                painter.line_segment([x_c + Vec2::new(d, -d), x_c + Vec2::new(-d, d)], stroke);
            } else {
                let arc1_x = center.x + r * 0.30;
                painter.line_segment(
                    [
                        Pos2::new(arc1_x, center.y - r * 0.26),
                        Pos2::new(arc1_x + r * 0.12, center.y),
                    ],
                    stroke,
                );
                painter.line_segment(
                    [
                        Pos2::new(arc1_x + r * 0.12, center.y),
                        Pos2::new(arc1_x, center.y + r * 0.26),
                    ],
                    stroke,
                );
                if level > 45 {
                    let arc2_x = center.x + r * 0.54;
                    painter.line_segment(
                        [
                            Pos2::new(arc2_x, center.y - r * 0.48),
                            Pos2::new(arc2_x + r * 0.16, center.y),
                        ],
                        stroke,
                    );
                    painter.line_segment(
                        [
                            Pos2::new(arc2_x + r * 0.16, center.y),
                            Pos2::new(arc2_x, center.y + r * 0.48),
                        ],
                        stroke,
                    );
                }
            }
        }
        IconKind::Radio => {
            painter.circle_filled(center, r * 0.18, color);
            painter.circle_stroke(center, r * 0.44, stroke);
            painter.circle_stroke(
                center,
                r * 0.72,
                Stroke::new(stroke_w * 0.85, with_alpha(color, 175)),
            );
        }
        IconKind::Cached => {
            painter.line_segment(
                [center + Vec2::new(0.0, -r * 0.55), center + Vec2::new(0.0, r * 0.28)],
                stroke,
            );
            painter.line_segment(
                [center + Vec2::new(-r * 0.32, -r * 0.04), center + Vec2::new(0.0, r * 0.28)],
                stroke,
            );
            painter.line_segment(
                [center + Vec2::new(r * 0.32, -r * 0.04), center + Vec2::new(0.0, r * 0.28)],
                stroke,
            );
            painter.line_segment(
                [center + Vec2::new(-r * 0.52, r * 0.56), center + Vec2::new(r * 0.52, r * 0.56)],
                stroke,
            );
        }
        IconKind::Check => {
            painter.line_segment(
                [center + Vec2::new(-r * 0.46, r * 0.04), center + Vec2::new(-r * 0.12, r * 0.38)],
                stroke,
            );
            painter.line_segment(
                [center + Vec2::new(-r * 0.12, r * 0.38), center + Vec2::new(r * 0.48, -r * 0.32)],
                stroke,
            );
        }
        IconKind::Alert => {
            painter.line_segment(
                [center + Vec2::new(0.0, -r * 0.48), center + Vec2::new(0.0, r * 0.14)],
                stroke,
            );
            painter.circle_filled(center + Vec2::new(0.0, r * 0.44), stroke_w * 0.7, color);
        }
        IconKind::Info => {
            painter.circle_filled(center + Vec2::new(0.0, -r * 0.38), stroke_w * 0.7, color);
            painter.line_segment(
                [center + Vec2::new(0.0, -r * 0.08), center + Vec2::new(0.0, r * 0.46)],
                stroke,
            );
        }
    }
}

/// Interactive tactile glass icon button with smooth hover halo and crisp vector glyph.
pub fn glass_icon_button(
    ui: &mut egui::Ui,
    size: Vec2,
    icon: IconKind,
    theme: &ThemeTokens,
    active: bool,
    primary_accent: bool,
    tooltip: &str,
) -> egui::Response {
    let (rect, response) = ui.allocate_exact_size(size, Sense::click());
    let hovered = response.hovered();
    // Light, short ease so hover and press feel soft instead of snapping.
    let t = ui
        .ctx()
        .animate_bool_with_time(response.id.with("hover"), hovered, 0.12);
    let press = if response.is_pointer_button_down_on() { 0.94 } else { 1.0 };
    let rect = Rect::from_center_size(rect.center(), rect.size() * press);
    let rounding = (size.x.min(size.y) * 0.34).clamp(8.0, 12.0);

    let idle_bg = if active {
        theme.accent_soft
    } else {
        with_alpha(theme.glass_base, if theme.dark { 110 } else { 150 })
    };
    let hover_bg = if primary_accent {
        lerp_color(theme.accent, Color32::WHITE, 0.12)
    } else {
        lerp_color(theme.accent_soft, theme.glass_elevated, 0.35)
    };
    let bg = if primary_accent {
        lerp_color(theme.accent, hover_bg, t)
    } else {
        lerp_color(idle_bg, hover_bg, t)
    };

    let idle_border = if active || primary_accent {
        theme.accent_border
    } else {
        with_alpha(theme.border, if theme.dark { 120 } else { 150 })
    };
    let border = lerp_color(idle_border, theme.accent_border, if primary_accent { 0.0 } else { t });

    if primary_accent || active || t > 0.02 {
        ui.painter().rect_filled(rect, Rounding::same(rounding), bg);
        ui.painter()
            .rect_stroke(rect, Rounding::same(rounding), Stroke::new(1.0_f32, border));
    } else {
        ui.painter().rect_filled(rect, Rounding::same(rounding), bg);
    }

    let icon_idle = if active { theme.accent } else { theme.text };
    let icon_color = if primary_accent {
        if theme.dark {
            Color32::from_rgb(10, 14, 24)
        } else {
            Color32::WHITE
        }
    } else {
        lerp_color(icon_idle, theme.accent, t)
    };

    paint_icon(
        ui.painter(),
        rect.center(),
        size.x.min(size.y) * 0.46,
        icon,
        icon_color,
    );

    if tooltip.is_empty() {
        response
    } else {
        response.on_hover_text(tooltip)
    }
}

/// Paint animated 4-bar equalizer indicator for active track playback.
pub fn paint_equalizer_bars(
    painter: &egui::Painter,
    rect: Rect,
    phase: f32,
    playing: bool,
    color: Color32,
) {
    let count = 4;
    let bar_w = (rect.width() / 7.0).max(2.0);
    let gap = (rect.width() - bar_w * count as f32) / (count as f32 - 1.0);
    let speeds = [5.8_f32, 7.9, 6.4, 8.7];
    let offsets = [0.2_f32, 1.5, 2.7, 0.9];

    for i in 0..count {
        let frac = if playing {
            0.25 + 0.72 * (0.5 + 0.5 * (phase * speeds[i] + offsets[i]).sin())
        } else {
            [0.35, 0.55, 0.42, 0.28][i]
        };
        let h = (rect.height() * frac).max(3.0);
        let x = rect.left() + i as f32 * (bar_w + gap);
        let bar_rect = Rect::from_min_max(
            Pos2::new(x, rect.bottom() - h),
            Pos2::new(x + bar_w, rect.bottom()),
        );
        painter.rect_filled(bar_rect, Rounding::same(bar_w * 0.5), color);
    }
}

/// Draw a crisp structured metadata pill badge.
pub fn paint_badge(
    ui: &mut egui::Ui,
    text: &str,
    text_color: Color32,
    bg_color: Color32,
    border_color: Color32,
    monospace: bool,
) {
    let font = if monospace {
        egui::FontId::monospace(10.5)
    } else {
        egui::FontId::proportional(10.5)
    };
    let galley = ui
        .painter()
        .layout_no_wrap(text.to_string(), font, text_color);
    let size = galley.size() + Vec2::new(12.0, 5.0);
    let (rect, _) = ui.allocate_exact_size(size, Sense::hover());
    ui.painter().rect_filled(rect, Rounding::same(6.0), bg_color);
    ui.painter()
        .rect_stroke(rect, Rounding::same(6.0), Stroke::new(1.0_f32, border_color));
    ui.painter().galley(
        Pos2::new(rect.left() + 6.0, rect.center().y - galley.size().y * 0.5),
        galley,
        text_color,
    );
}

/// Custom tactile scrub / slider bar with recessed glass track, glowing progress fill,
/// and interactive hover thumb.
pub fn scrub_bar(
    ui: &mut egui::Ui,
    _id_salt: &str,
    width: f32,
    height: f32,
    fraction: f32,
    theme: &ThemeTokens,
    enabled: bool,
) -> (egui::Response, Option<f32>) {
    let (rect, response) =
        ui.allocate_exact_size(Vec2::new(width.max(40.0), height), Sense::click_and_drag());

    let frac = fraction.clamp(0.0, 1.0);
    let hovered = enabled && (response.hovered() || response.dragged());
    let track_h = if hovered { 6.0 } else { 4.5 };
    let track_rect = Rect::from_center_size(rect.center(), Vec2::new(rect.width(), track_h));

    ui.painter().rect_filled(
        track_rect,
        Rounding::same(track_h * 0.5),
        theme.glass_recessed,
    );
    ui.painter().rect_stroke(
        track_rect,
        Rounding::same(track_h * 0.5),
        Stroke::new(1.0_f32, theme.border_strong),
    );

    let fill_w = (track_rect.width() * frac).max(0.0);
    if fill_w > 1.0 {
        let fill_rect = Rect::from_min_size(track_rect.min, Vec2::new(fill_w, track_h));
        let fill_color = if enabled {
            theme.accent
        } else {
            theme.text_faint
        };
        ui.painter()
            .rect_filled(fill_rect, Rounding::same(track_h * 0.5), fill_color);
    }

    if enabled && (hovered || frac > 0.0) {
        let thumb_x = track_rect.left() + fill_w;
        let thumb_r = if hovered { 6.5 } else { 4.0 };
        let thumb_center = Pos2::new(thumb_x, track_rect.center().y);
        if hovered {
            ui.painter()
                .circle_filled(thumb_center, thumb_r + 3.5, with_alpha(theme.accent, 65));
        }
        ui.painter().circle_filled(thumb_center, thumb_r, theme.text);
        ui.painter().circle_stroke(
            thumb_center,
            thumb_r,
            Stroke::new(1.5_f32, theme.accent),
        );
    }

    let mut updated = None;
    if enabled && (response.clicked() || response.dragged()) {
        if let Some(pos) = ui.ctx().pointer_interact_pos() {
            let new_frac = ((pos.x - track_rect.left()) / track_rect.width()).clamp(0.0, 1.0);
            updated = Some(new_frac);
        }
    }

    (response, updated)
}
