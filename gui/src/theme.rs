//! Design tokens, liquid-glass theme palettes, and persisted GUI configuration.

use eframe::egui::{self, Color32};
use serde::{Deserialize, Serialize};

use crate::model::config_dir;

#[derive(Debug, Clone, Copy, PartialEq, Eq, Serialize, Deserialize, Default)]
#[serde(rename_all = "snake_case")]
pub enum ThemeId {
    #[default]
    Midnight,
    Graphite,
    Paper,
    Ember,
    Forest,
    Frost,
    FrostDark,
    Glacier,
    Noir,
}

impl ThemeId {
    pub const ALL: [ThemeId; 9] = [
        ThemeId::Midnight,
        ThemeId::Graphite,
        ThemeId::Paper,
        ThemeId::Ember,
        ThemeId::Forest,
        ThemeId::Frost,
        ThemeId::FrostDark,
        ThemeId::Glacier,
        ThemeId::Noir,
    ];

    pub fn name(self) -> &'static str {
        match self {
            ThemeId::Midnight => "Obsidian",
            ThemeId::Graphite => "Graphite",
            ThemeId::Paper => "Paper",
            ThemeId::Ember => "Ember",
            ThemeId::Forest => "Forest",
            ThemeId::Frost => "White Frost",
            ThemeId::FrostDark => "Frost Night",
            ThemeId::Glacier => "Glacier",
            ThemeId::Noir => "Noir",
        }
    }

    pub fn subtitle(self) -> &'static str {
        match self {
            ThemeId::Midnight => "Deep slate & cobalt glass",
            ThemeId::Graphite => "Carbon hardware & sage",
            ThemeId::Paper => "Daylight alabaster frost",
            ThemeId::Ember => "Espresso & burnished amber",
            ThemeId::Forest => "Spruce dark & jade tint",
            ThemeId::Frost => "Bright milk glass & iced blue",
            ThemeId::FrostDark => "Dark smoke glass & glacier blue",
            ThemeId::Glacier => "Pale ice glass & steel blue",
            ThemeId::Noir => "Black glass & silver light",
        }
    }

    /// The matching palette in the other brightness. Used by the quick switch.
    pub fn counterpart(self) -> ThemeId {
        match self {
            ThemeId::Frost | ThemeId::Glacier | ThemeId::Paper => ThemeId::FrostDark,
            ThemeId::FrostDark | ThemeId::Noir => ThemeId::Frost,
            _ => ThemeId::Frost,
        }
    }

    pub fn is_light(self) -> bool {
        matches!(self, ThemeId::Frost | ThemeId::Glacier | ThemeId::Paper)
    }
}

#[derive(Debug, Clone, Serialize, Deserialize)]
#[serde(default)]
pub struct GuiConfig {
    pub theme: ThemeId,
    pub compact_density: bool,
    pub reduce_motion: bool,
    pub dynamic_artwork_tint: bool,
    pub queue_open: bool,
    /// Folder on disk that holds the user's own audio files.
    pub music_folder: Option<String>,
    /// Recommended feed built from listening history.
    pub feed_enabled: bool,
}

impl Default for GuiConfig {
    fn default() -> Self {
        Self {
            theme: ThemeId::Midnight,
            compact_density: false,
            reduce_motion: false,
            dynamic_artwork_tint: true,
            queue_open: true,
            music_folder: None,
            feed_enabled: true,
        }
    }
}

impl GuiConfig {
    pub fn load() -> Self {
        let Some(dir) = config_dir() else {
            return Self::default();
        };
        let path = dir.join("gui.json");
        let Ok(raw) = std::fs::read_to_string(path) else {
            return Self::default();
        };
        serde_json::from_str(&raw).unwrap_or_default()
    }

    pub fn save(&self) {
        let Some(dir) = config_dir() else {
            return;
        };
        if std::fs::create_dir_all(&dir).is_err() {
            return;
        }
        let path = dir.join("gui.json");
        if let Ok(json) = serde_json::to_string_pretty(self) {
            let _ = std::fs::write(path, json);
        }
    }
}

#[derive(Debug, Clone)]
pub struct ThemeTokens {
    pub dark: bool,
    pub bg_top: Color32,
    pub bg_bottom: Color32,
    pub bg_ambient: Color32,
    pub glass_base: Color32,
    pub glass_elevated: Color32,
    pub glass_recessed: Color32,
    pub glass_sheen_top: Color32,
    pub rim_highlight: Color32,
    pub border: Color32,
    pub border_strong: Color32,
    pub shadow: Color32,
    pub text: Color32,
    pub text_dim: Color32,
    pub text_faint: Color32,
    pub accent: Color32,
    pub accent_soft: Color32,
    pub accent_border: Color32,
    pub success: Color32,
    pub warning: Color32,
    pub danger: Color32,
    pub grain_alpha: u8,
}

impl ThemeTokens {
    pub fn for_id(id: ThemeId) -> Self {
        match id {
            ThemeId::Midnight => Self {
                dark: true,
                bg_top: Color32::from_rgb(9, 12, 20),
                bg_bottom: Color32::from_rgb(15, 20, 34),
                bg_ambient: Color32::from_rgb(38, 56, 96),
                glass_base: Color32::from_rgba_unmultiplied(20, 26, 42, 56),
                glass_elevated: Color32::from_rgba_unmultiplied(30, 38, 58, 70),
                glass_recessed: Color32::from_rgba_unmultiplied(12, 16, 28, 44),
                glass_sheen_top: Color32::from_rgba_unmultiplied(255, 255, 255, 28),
                rim_highlight: Color32::from_rgba_unmultiplied(238, 246, 255, 150),
                border: Color32::from_rgba_unmultiplied(225, 236, 255, 46),
                border_strong: Color32::from_rgba_unmultiplied(230, 240, 255, 82),
                shadow: Color32::from_rgba_unmultiplied(2, 4, 10, 90),
                text: Color32::from_rgb(244, 247, 255),
                text_dim: Color32::from_rgb(172, 184, 212),
                text_faint: Color32::from_rgb(118, 132, 164),
                accent: Color32::from_rgb(120, 164, 255),
                accent_soft: Color32::from_rgba_unmultiplied(120, 164, 255, 42),
                accent_border: Color32::from_rgba_unmultiplied(120, 164, 255, 130),
                success: Color32::from_rgb(89, 214, 160),
                warning: Color32::from_rgb(242, 196, 107),
                danger: Color32::from_rgb(249, 114, 133),
                grain_alpha: 4,
            },
            ThemeId::Graphite => Self {
                dark: true,
                bg_top: Color32::from_rgb(13, 14, 18),
                bg_bottom: Color32::from_rgb(21, 23, 28),
                bg_ambient: Color32::from_rgb(46, 54, 48),
                glass_base: Color32::from_rgba_unmultiplied(26, 28, 34, 56),
                glass_elevated: Color32::from_rgba_unmultiplied(38, 41, 48, 70),
                glass_recessed: Color32::from_rgba_unmultiplied(20, 22, 27, 44),
                glass_sheen_top: Color32::from_rgba_unmultiplied(255, 255, 255, 26),
                rim_highlight: Color32::from_rgba_unmultiplied(248, 252, 246, 142),
                border: Color32::from_rgba_unmultiplied(255, 255, 255, 44),
                border_strong: Color32::from_rgba_unmultiplied(255, 255, 255, 80),
                shadow: Color32::from_rgba_unmultiplied(0, 0, 0, 95),
                text: Color32::from_rgb(244, 246, 248),
                text_dim: Color32::from_rgb(172, 176, 186),
                text_faint: Color32::from_rgb(116, 121, 132),
                accent: Color32::from_rgb(174, 229, 126),
                accent_soft: Color32::from_rgba_unmultiplied(174, 229, 126, 40),
                accent_border: Color32::from_rgba_unmultiplied(174, 229, 126, 124),
                success: Color32::from_rgb(103, 217, 162),
                warning: Color32::from_rgb(233, 196, 106),
                danger: Color32::from_rgb(250, 120, 132),
                grain_alpha: 4,
            },
            ThemeId::Paper => Self {
                dark: false,
                bg_top: Color32::from_rgb(242, 239, 233),
                bg_bottom: Color32::from_rgb(228, 224, 216),
                bg_ambient: Color32::from_rgb(198, 204, 222),
                glass_base: Color32::from_rgba_unmultiplied(253, 252, 249, 96),
                glass_elevated: Color32::from_rgba_unmultiplied(255, 255, 255, 122),
                glass_recessed: Color32::from_rgba_unmultiplied(236, 233, 227, 72),
                glass_sheen_top: Color32::from_rgba_unmultiplied(255, 255, 255, 120),
                rim_highlight: Color32::from_rgba_unmultiplied(255, 255, 255, 230),
                border: Color32::from_rgba_unmultiplied(24, 26, 35, 28),
                border_strong: Color32::from_rgba_unmultiplied(24, 26, 35, 58),
                shadow: Color32::from_rgba_unmultiplied(28, 30, 42, 28),
                text: Color32::from_rgb(22, 24, 34),
                text_dim: Color32::from_rgb(86, 92, 108),
                text_faint: Color32::from_rgb(138, 144, 158),
                accent: Color32::from_rgb(76, 82, 204),
                accent_soft: Color32::from_rgba_unmultiplied(76, 82, 204, 30),
                accent_border: Color32::from_rgba_unmultiplied(76, 82, 204, 115),
                success: Color32::from_rgb(20, 134, 92),
                warning: Color32::from_rgb(166, 112, 14),
                danger: Color32::from_rgb(204, 58, 76),
                grain_alpha: 3,
            },
            ThemeId::Ember => Self {
                dark: true,
                bg_top: Color32::from_rgb(21, 15, 11),
                bg_bottom: Color32::from_rgb(33, 23, 16),
                bg_ambient: Color32::from_rgb(82, 52, 28),
                glass_base: Color32::from_rgba_unmultiplied(40, 30, 22, 56),
                glass_elevated: Color32::from_rgba_unmultiplied(56, 42, 30, 70),
                glass_recessed: Color32::from_rgba_unmultiplied(28, 20, 15, 44),
                glass_sheen_top: Color32::from_rgba_unmultiplied(255, 236, 206, 26),
                rim_highlight: Color32::from_rgba_unmultiplied(255, 232, 198, 130),
                border: Color32::from_rgba_unmultiplied(255, 230, 194, 44),
                border_strong: Color32::from_rgba_unmultiplied(255, 230, 194, 80),
                shadow: Color32::from_rgba_unmultiplied(8, 4, 2, 95),
                text: Color32::from_rgb(252, 242, 226),
                text_dim: Color32::from_rgb(204, 180, 148),
                text_faint: Color32::from_rgb(150, 126, 98),
                accent: Color32::from_rgb(234, 176, 92),
                accent_soft: Color32::from_rgba_unmultiplied(234, 176, 92, 42),
                accent_border: Color32::from_rgba_unmultiplied(234, 176, 92, 126),
                success: Color32::from_rgb(124, 204, 152),
                warning: Color32::from_rgb(242, 192, 104),
                danger: Color32::from_rgb(250, 132, 122),
                grain_alpha: 4,
            },
            ThemeId::Forest => Self {
                dark: true,
                bg_top: Color32::from_rgb(7, 17, 13),
                bg_bottom: Color32::from_rgb(12, 28, 21),
                bg_ambient: Color32::from_rgb(26, 70, 52),
                glass_base: Color32::from_rgba_unmultiplied(18, 38, 30, 56),
                glass_elevated: Color32::from_rgba_unmultiplied(26, 52, 42, 70),
                glass_recessed: Color32::from_rgba_unmultiplied(10, 26, 20, 44),
                glass_sheen_top: Color32::from_rgba_unmultiplied(232, 255, 244, 26),
                rim_highlight: Color32::from_rgba_unmultiplied(220, 255, 240, 140),
                border: Color32::from_rgba_unmultiplied(214, 255, 238, 42),
                border_strong: Color32::from_rgba_unmultiplied(214, 255, 238, 78),
                shadow: Color32::from_rgba_unmultiplied(2, 8, 5, 90),
                text: Color32::from_rgb(238, 250, 244),
                text_dim: Color32::from_rgb(162, 204, 186),
                text_faint: Color32::from_rgb(108, 148, 130),
                accent: Color32::from_rgb(94, 221, 164),
                accent_soft: Color32::from_rgba_unmultiplied(94, 221, 164, 40),
                accent_border: Color32::from_rgba_unmultiplied(94, 221, 164, 122),
                success: Color32::from_rgb(110, 231, 183),
                warning: Color32::from_rgb(231, 198, 107),
                danger: Color32::from_rgb(252, 124, 132),
                grain_alpha: 4,
            },
            ThemeId::Frost => Self {
                dark: false,
                bg_top: Color32::from_rgb(250, 252, 255),
                bg_bottom: Color32::from_rgb(233, 241, 250),
                bg_ambient: Color32::from_rgb(202, 218, 240),
                glass_base: Color32::from_rgba_unmultiplied(255, 255, 255, 112),
                glass_elevated: Color32::from_rgba_unmultiplied(255, 255, 255, 158),
                glass_recessed: Color32::from_rgba_unmultiplied(240, 246, 253, 88),
                glass_sheen_top: Color32::from_rgba_unmultiplied(255, 255, 255, 148),
                rim_highlight: Color32::from_rgba_unmultiplied(255, 255, 255, 235),
                border: Color32::from_rgba_unmultiplied(56, 86, 122, 32),
                border_strong: Color32::from_rgba_unmultiplied(56, 86, 122, 62),
                shadow: Color32::from_rgba_unmultiplied(70, 92, 122, 34),
                text: Color32::from_rgb(26, 35, 50),
                text_dim: Color32::from_rgb(88, 104, 126),
                text_faint: Color32::from_rgb(140, 154, 176),
                accent: Color32::from_rgb(58, 122, 210),
                accent_soft: Color32::from_rgba_unmultiplied(58, 122, 210, 30),
                accent_border: Color32::from_rgba_unmultiplied(58, 122, 210, 115),
                success: Color32::from_rgb(18, 132, 96),
                warning: Color32::from_rgb(160, 112, 18),
                danger: Color32::from_rgb(198, 64, 84),
                grain_alpha: 2,
            },
            ThemeId::FrostDark => Self {
                dark: true,
                bg_top: Color32::from_rgb(12, 18, 28),
                bg_bottom: Color32::from_rgb(20, 30, 44),
                bg_ambient: Color32::from_rgb(44, 78, 116),
                glass_base: Color32::from_rgba_unmultiplied(28, 40, 56, 62),
                glass_elevated: Color32::from_rgba_unmultiplied(38, 54, 74, 76),
                glass_recessed: Color32::from_rgba_unmultiplied(18, 27, 39, 50),
                glass_sheen_top: Color32::from_rgba_unmultiplied(226, 240, 255, 30),
                rim_highlight: Color32::from_rgba_unmultiplied(226, 242, 255, 150),
                border: Color32::from_rgba_unmultiplied(210, 232, 255, 48),
                border_strong: Color32::from_rgba_unmultiplied(214, 236, 255, 86),
                shadow: Color32::from_rgba_unmultiplied(2, 6, 12, 95),
                text: Color32::from_rgb(240, 247, 255),
                text_dim: Color32::from_rgb(176, 194, 218),
                text_faint: Color32::from_rgb(124, 146, 176),
                accent: Color32::from_rgb(126, 196, 255),
                accent_soft: Color32::from_rgba_unmultiplied(126, 196, 255, 44),
                accent_border: Color32::from_rgba_unmultiplied(126, 196, 255, 132),
                success: Color32::from_rgb(92, 216, 176),
                warning: Color32::from_rgb(240, 200, 118),
                danger: Color32::from_rgb(248, 126, 146),
                grain_alpha: 3,
            },
            ThemeId::Glacier => Self {
                dark: false,
                bg_top: Color32::from_rgb(246, 250, 255),
                bg_bottom: Color32::from_rgb(224, 237, 250),
                bg_ambient: Color32::from_rgb(186, 208, 236),
                glass_base: Color32::from_rgba_unmultiplied(255, 255, 255, 122),
                glass_elevated: Color32::from_rgba_unmultiplied(255, 255, 255, 168),
                glass_recessed: Color32::from_rgba_unmultiplied(236, 245, 254, 96),
                glass_sheen_top: Color32::from_rgba_unmultiplied(255, 255, 255, 156),
                rim_highlight: Color32::from_rgba_unmultiplied(255, 255, 255, 238),
                border: Color32::from_rgba_unmultiplied(48, 80, 118, 34),
                border_strong: Color32::from_rgba_unmultiplied(48, 80, 118, 66),
                shadow: Color32::from_rgba_unmultiplied(60, 86, 120, 34),
                text: Color32::from_rgb(20, 32, 48),
                text_dim: Color32::from_rgb(74, 94, 120),
                text_faint: Color32::from_rgb(126, 144, 168),
                accent: Color32::from_rgb(36, 108, 176),
                accent_soft: Color32::from_rgba_unmultiplied(36, 108, 176, 28),
                accent_border: Color32::from_rgba_unmultiplied(36, 108, 176, 112),
                success: Color32::from_rgb(16, 126, 100),
                warning: Color32::from_rgb(152, 106, 16),
                danger: Color32::from_rgb(190, 56, 76),
                grain_alpha: 2,
            },
            ThemeId::Noir => Self {
                dark: true,
                bg_top: Color32::from_rgb(6, 6, 8),
                bg_bottom: Color32::from_rgb(12, 12, 16),
                bg_ambient: Color32::from_rgb(48, 48, 56),
                glass_base: Color32::from_rgba_unmultiplied(18, 18, 22, 62),
                glass_elevated: Color32::from_rgba_unmultiplied(30, 30, 36, 78),
                glass_recessed: Color32::from_rgba_unmultiplied(12, 12, 16, 52),
                glass_sheen_top: Color32::from_rgba_unmultiplied(255, 255, 255, 34),
                rim_highlight: Color32::from_rgba_unmultiplied(255, 255, 255, 168),
                border: Color32::from_rgba_unmultiplied(255, 255, 255, 50),
                border_strong: Color32::from_rgba_unmultiplied(255, 255, 255, 92),
                shadow: Color32::from_rgba_unmultiplied(0, 0, 0, 110),
                text: Color32::from_rgb(248, 248, 250),
                text_dim: Color32::from_rgb(182, 182, 190),
                text_faint: Color32::from_rgb(128, 128, 138),
                accent: Color32::from_rgb(226, 230, 240),
                accent_soft: Color32::from_rgba_unmultiplied(226, 230, 240, 34),
                accent_border: Color32::from_rgba_unmultiplied(226, 230, 240, 120),
                success: Color32::from_rgb(130, 220, 178),
                warning: Color32::from_rgb(232, 200, 130),
                danger: Color32::from_rgb(244, 130, 140),
                grain_alpha: 3,
            },
        }
    }

    pub fn apply_to_egui(&self, ctx: &egui::Context, compact: bool) {
        let mut style = (*ctx.style()).clone();
        style.visuals = if self.dark {
            egui::Visuals::dark()
        } else {
            egui::Visuals::light()
        };
        style.visuals.override_text_color = Some(self.text);
        style.visuals.panel_fill = Color32::TRANSPARENT;
        style.visuals.window_fill = self.glass_elevated;
        style.visuals.extreme_bg_color = self.glass_recessed;
        style.visuals.faint_bg_color = self.glass_base;
        style.visuals.window_stroke = egui::Stroke::new(1.0_f32, self.border_strong);
        style.visuals.window_rounding = egui::Rounding::same(16.0);
        style.visuals.selection.bg_fill = self.accent_soft;
        style.visuals.selection.stroke = egui::Stroke::new(1.0_f32, self.accent_border);

        style.visuals.widgets.noninteractive.bg_fill = self.glass_base;
        style.visuals.widgets.noninteractive.fg_stroke = egui::Stroke::new(1.0_f32, self.text_dim);
        style.visuals.widgets.noninteractive.bg_stroke = egui::Stroke::new(1.0_f32, self.border);

        style.visuals.widgets.inactive.bg_fill = self.glass_elevated;
        style.visuals.widgets.inactive.fg_stroke = egui::Stroke::new(1.0_f32, self.text);
        style.visuals.widgets.inactive.bg_stroke = egui::Stroke::new(1.0_f32, self.border);
        style.visuals.widgets.inactive.rounding = egui::Rounding::same(10.0);

        style.visuals.widgets.hovered.bg_fill = self.accent_soft;
        style.visuals.widgets.hovered.fg_stroke = egui::Stroke::new(1.0_f32, self.text);
        style.visuals.widgets.hovered.bg_stroke = egui::Stroke::new(1.0_f32, self.accent_border);
        style.visuals.widgets.hovered.rounding = egui::Rounding::same(10.0);

        style.visuals.widgets.active.bg_fill = self.accent_soft;
        style.visuals.widgets.active.fg_stroke = egui::Stroke::new(1.2_f32, self.accent);
        style.visuals.widgets.active.bg_stroke = egui::Stroke::new(1.0_f32, self.accent);
        style.visuals.widgets.active.rounding = egui::Rounding::same(10.0);

        style.spacing.button_padding = if compact {
            egui::vec2(10.0, 5.0)
        } else {
            egui::vec2(13.0, 7.0)
        };
        style.spacing.item_spacing = if compact {
            egui::vec2(6.0, 6.0)
        } else {
            egui::vec2(8.0, 8.0)
        };
        style.spacing.scroll.bar_width = 5.0;
        style.spacing.scroll.floating = true;

        ctx.set_style(style);
    }
}

pub fn lerp_color(a: Color32, b: Color32, t: f32) -> Color32 {
    let t = t.clamp(0.0, 1.0);
    let inv = 1.0 - t;
    Color32::from_rgba_unmultiplied(
        (a.r() as f32 * inv + b.r() as f32 * t).round() as u8,
        (a.g() as f32 * inv + b.g() as f32 * t).round() as u8,
        (a.b() as f32 * inv + b.b() as f32 * t).round() as u8,
        (a.a() as f32 * inv + b.a() as f32 * t).round() as u8,
    )
}

pub fn with_alpha(c: Color32, alpha: u8) -> Color32 {
    Color32::from_rgba_unmultiplied(c.r(), c.g(), c.b(), alpha)
}
