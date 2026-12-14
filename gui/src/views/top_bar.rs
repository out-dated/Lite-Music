//! Top studio status bar with brand mark, live engine telemetry, and quick drawers.

use eframe::egui::{self, RichText, Rounding, Stroke, Vec2};

use crate::app::LiteMusicApp;
use crate::glass::{glass_frame, glass_icon_button, paint_icon, GlassLevel, IconKind};
use crate::model::{BridgeState, PlaybackStatus};
use crate::theme::{with_alpha, ThemeTokens};

pub fn render(app: &mut LiteMusicApp, ctx: &egui::Context, theme: &ThemeTokens) {
    egui::TopBottomPanel::top("studio_top_bar")
        .frame(egui::Frame::none().inner_margin(egui::Margin {
            left: 16.0,
            right: 16.0,
            // On macOS the traffic lights float over the app. Leave room for
            // them, so the header is below the window buttons.
            top: if cfg!(target_os = "macos") { 34.0 } else { 12.0 },
            bottom: 8.0,
        }))
        .show_separator_line(false)
        .show(ctx, |ui| {
            glass_frame(
                ui,
                15.0,
                Vec2::new(14.0, 8.0),
                GlassLevel::Elevated,
                theme,
                false,
                |ui| {
                    ui.set_min_width(ui.available_width());
                    ui.horizontal(|ui| {
                        // Brand mark
                        let (icon_rect, _) =
                            ui.allocate_exact_size(Vec2::splat(26.0), egui::Sense::hover());
                        ui.painter()
                            .rect_filled(icon_rect, Rounding::same(8.0), theme.accent_soft);
                        ui.painter().rect_stroke(
                            icon_rect,
                            Rounding::same(8.0),
                            Stroke::new(1.0_f32, theme.accent_border),
                        );
                        paint_icon(
                            ui.painter(),
                            icon_rect.center(),
                            15.0,
                            IconKind::Waveform,
                            theme.accent,
                        );

                        ui.add_space(6.0);
                        ui.label(
                            RichText::new("Lite Music")
                                .size(15.0)
                                .strong()
                                .color(theme.text),
                        );

                        ui.add_space(10.0);

                        // Engine & playback telemetry dot
                        let (dot_col, status_text) = match app.bridge_state {
                            BridgeState::Online => {
                                if !app.status_banner.is_empty() {
                                    (theme.accent, app.status_banner.as_str())
                                } else if app.status == PlaybackStatus::Loading {
                                    (theme.accent, "Resolving audio...")
                                } else {
                                    (theme.success, "Engine Ready")
                                }
                            }
                            BridgeState::Starting => (theme.warning, "Starting..."),
                            BridgeState::Offline => (theme.text_faint, "Offline"),
                            BridgeState::Error => (theme.danger, "Engine Error"),
                        };

                        let (dot_r, _) =
                            ui.allocate_exact_size(Vec2::new(10.0, 14.0), egui::Sense::hover());
                        ui.painter().circle_filled(dot_r.center(), 3.5, dot_col);
                        ui.label(
                            RichText::new(status_text)
                                .size(12.0)
                                .color(if app.status_banner.is_empty() {
                                    theme.text_dim
                                } else {
                                    theme.accent
                                }),
                        );

                        // Right controls
                        ui.with_layout(egui::Layout::right_to_left(egui::Align::Center), |ui| {
                            if glass_icon_button(
                                ui,
                                Vec2::splat(30.0),
                                IconKind::Settings,
                                theme,
                                app.prefs_open,
                                false,
                                "Theme & Preferences",
                            )
                            .clicked()
                            {
                                app.prefs_open = !app.prefs_open;
                            }

                            ui.add_space(4.0);

                            // Queue toggle pill
                            let queue_text = if app.queue.is_empty() {
                                "Queue".to_string()
                            } else {
                                format!("Queue · {}", app.queue.len())
                            };
                            let queue_btn = ui.add(
                                egui::Button::new(
                                    RichText::new(queue_text).size(12.0).strong().color(
                                        if app.config.queue_open {
                                            theme.accent
                                        } else {
                                            theme.text
                                        },
                                    ),
                                )
                                .fill(if app.config.queue_open {
                                    theme.accent_soft
                                } else {
                                    with_alpha(theme.glass_recessed, 190)
                                })
                                .stroke(Stroke::new(
                                    1.0_f32,
                                    if app.config.queue_open {
                                        theme.accent_border
                                    } else {
                                        theme.border_strong
                                    },
                                ))
                                .rounding(Rounding::same(10.0)),
                            );
                            if queue_btn.clicked() {
                                app.config.queue_open = !app.config.queue_open;
                                app.config.save();
                            }

                            ui.add_space(4.0);

                            // DSP FX button
                            let dsp_active = !app.dsp.is_neutral();
                            let dsp_label = if dsp_active { "FX · On" } else { "FX" };
                            let dsp_btn = ui.add(
                                egui::Button::new(
                                    RichText::new(dsp_label).size(12.0).strong().color(
                                        if app.dsp_open || dsp_active {
                                            theme.accent
                                        } else {
                                            theme.text
                                        },
                                    ),
                                )
                                .fill(if app.dsp_open || dsp_active {
                                    theme.accent_soft
                                } else {
                                    with_alpha(theme.glass_recessed, 190)
                                })
                                .stroke(Stroke::new(
                                    1.0_f32,
                                    if app.dsp_open || dsp_active {
                                        theme.accent_border
                                    } else {
                                        theme.border_strong
                                    },
                                ))
                                .rounding(Rounding::same(10.0)),
                            );
                            if dsp_btn.clicked() {
                                app.dsp_open = !app.dsp_open;
                            }

                            ui.add_space(4.0);

                            // Active theme pill (opens theme picker)
                            let theme_btn = ui.add(
                                egui::Button::new(
                                    RichText::new(app.config.theme.name())
                                        .size(11.5)
                                        .color(theme.text_dim),
                                )
                                .fill(with_alpha(theme.glass_recessed, 175))
                                .stroke(Stroke::new(1.0_f32, theme.border))
                                .rounding(Rounding::same(10.0)),
                            );
                            if theme_btn.on_hover_text("Change liquid-glass theme").clicked() {
                                app.prefs_open = !app.prefs_open;
                            }
                        });
                    });
                },
            );
        });
}
