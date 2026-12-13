//! Floating liquid-glass DSP Audio FX popover, Theme Studio preferences, and toast stack.

use std::time::Duration;

use eframe::egui::{self, RichText, Rounding, Stroke, Vec2};

use crate::app::LiteMusicApp;
use crate::glass::{
    glass_frame, glass_icon_button, paint_badge, paint_glass_panel, paint_icon, GlassLevel,
    IconKind,
};
use crate::model::{DspSettings, ToastKind};
use crate::theme::{with_alpha, ThemeId, ThemeTokens};

pub fn render_dsp_window(app: &mut LiteMusicApp, ctx: &egui::Context, theme: &ThemeTokens) {
    if !app.dsp_open {
        return;
    }

    let mut open = app.dsp_open;
    egui::Window::new("Audio FX · DSP Studio")
        .id(egui::Id::new("dsp_studio_window"))
        .open(&mut open)
        .resizable(false)
        .collapsible(false)
        .title_bar(false)
        .default_width(430.0)
        .frame(egui::Frame::none())
        .show(ctx, |ui| {
            glass_frame(
                ui,
                18.0,
                Vec2::new(18.0, 16.0),
                GlassLevel::Elevated,
                theme,
                true,
                |ui| {
                    ui.set_min_width(390.0);
                    ui.horizontal(|ui| {
                        let (ir, _) = ui.allocate_exact_size(Vec2::splat(22.0), egui::Sense::hover());
                        paint_icon(ui.painter(), ir.center(), 16.0, IconKind::Dsp, theme.accent);
                        ui.label(
                            RichText::new("Audio FX · MPV Filter Chain")
                                .size(15.0)
                                .strong()
                                .color(theme.text),
                        );
                        ui.with_layout(egui::Layout::right_to_left(egui::Align::Center), |ui| {
                            if glass_icon_button(
                                ui,
                                Vec2::splat(24.0),
                                IconKind::Close,
                                theme,
                                false,
                                false,
                                "Close (Esc)",
                            )
                            .clicked()
                            {
                                app.dsp_open = false;
                            }
                        });
                    });

                    ui.add_space(10.0);

                    // Bass
                    let mut changed = false;
                    ui.horizontal(|ui| {
                        ui.allocate_ui_with_layout(
                            Vec2::new(115.0, 22.0),
                            egui::Layout::left_to_right(egui::Align::Center),
                            |ui| {
                                ui.label(RichText::new("Bass Shelf").size(13.0).color(theme.text));
                            },
                        );
                        let mut bass = app.dsp.bass_db;
                        ui.add(
                            egui::Slider::new(&mut bass, -12.0..=12.0)
                                .step_by(0.5)
                                .show_value(false),
                        );
                        if (bass - app.dsp.bass_db).abs() > f64::EPSILON {
                            app.dsp.bass_db = bass;
                            changed = true;
                        }
                        ui.with_layout(egui::Layout::right_to_left(egui::Align::Center), |ui| {
                            ui.label(
                                RichText::new(format!("{:+.1} dB", app.dsp.bass_db))
                                    .size(11.5)
                                    .monospace()
                                    .color(theme.accent),
                            );
                        });
                    });

                    ui.add_space(6.0);

                    // Preamp
                    ui.horizontal(|ui| {
                        ui.allocate_ui_with_layout(
                            Vec2::new(115.0, 22.0),
                            egui::Layout::left_to_right(egui::Align::Center),
                            |ui| {
                                ui.label(RichText::new("Preamp Gain").size(13.0).color(theme.text));
                            },
                        );
                        let mut gain = app.dsp.gain_db;
                        ui.add(
                            egui::Slider::new(&mut gain, -12.0..=12.0)
                                .step_by(0.5)
                                .show_value(false),
                        );
                        if (gain - app.dsp.gain_db).abs() > f64::EPSILON {
                            app.dsp.gain_db = gain;
                            changed = true;
                        }
                        ui.with_layout(egui::Layout::right_to_left(egui::Align::Center), |ui| {
                            ui.label(
                                RichText::new(format!("{:+.1} dB", app.dsp.gain_db))
                                    .size(11.5)
                                    .monospace()
                                    .color(theme.accent),
                            );
                        });
                    });

                    ui.add_space(6.0);

                    // Speed
                    ui.horizontal(|ui| {
                        ui.allocate_ui_with_layout(
                            Vec2::new(115.0, 22.0),
                            egui::Layout::left_to_right(egui::Align::Center),
                            |ui| {
                                ui.label(RichText::new("Tempo Speed").size(13.0).color(theme.text));
                            },
                        );
                        let mut speed = app.dsp.speed;
                        ui.add(
                            egui::Slider::new(&mut speed, 0.75..=1.5)
                                .step_by(0.05)
                                .show_value(false),
                        );
                        if (speed - app.dsp.speed).abs() > f64::EPSILON {
                            app.dsp.speed = speed;
                            changed = true;
                        }
                        ui.with_layout(egui::Layout::right_to_left(egui::Align::Center), |ui| {
                            ui.label(
                                RichText::new(format!("{:.2}×", app.dsp.speed))
                                    .size(11.5)
                                    .monospace()
                                    .color(theme.accent),
                            );
                        });
                    });

                    ui.add_space(6.0);

                    // Pitch
                    ui.horizontal(|ui| {
                        ui.allocate_ui_with_layout(
                            Vec2::new(115.0, 22.0),
                            egui::Layout::left_to_right(egui::Align::Center),
                            |ui| {
                                ui.label(RichText::new("Pitch Shift").size(13.0).color(theme.text));
                            },
                        );
                        let mut pitch = app.dsp.pitch_semitones as f32;
                        ui.add(
                            egui::Slider::new(&mut pitch, -12.0..=12.0)
                                .step_by(1.0)
                                .show_value(false),
                        );
                        let pitch_i = pitch.round() as i32;
                        if pitch_i != app.dsp.pitch_semitones {
                            app.dsp.pitch_semitones = pitch_i;
                            changed = true;
                        }
                        ui.with_layout(egui::Layout::right_to_left(egui::Align::Center), |ui| {
                            ui.label(
                                RichText::new(format!("{:+} st", app.dsp.pitch_semitones))
                                    .size(11.5)
                                    .monospace()
                                    .color(theme.accent),
                            );
                        });
                    });

                    ui.add_space(8.0);

                    // Loudness normalization
                    ui.horizontal(|ui| {
                        let mut norm = app.dsp.normalize;
                        if ui
                            .checkbox(&mut norm, RichText::new("Loudness Normalization").size(13.0))
                            .changed()
                        {
                            app.dsp.normalize = norm;
                            changed = true;
                        }
                        paint_badge(
                            ui,
                            "EBU R128 · -14 LUFS",
                            theme.text_dim,
                            theme.glass_recessed,
                            theme.border,
                            true,
                        );
                    });

                    ui.add_space(12.0);
                    ui.label(
                        RichText::new("PRESETS")
                            .size(10.5)
                            .strong()
                            .color(theme.text_faint),
                    );
                    ui.add_space(4.0);

                    ui.horizontal_wrapped(|ui| {
                        for (name, preset) in DspSettings::presets() {
                            let active = app.dsp == preset;
                            let btn = ui.add(
                                egui::Button::new(
                                    RichText::new(name).size(12.0).color(if active {
                                        theme.accent
                                    } else {
                                        theme.text
                                    }),
                                )
                                .fill(if active {
                                    theme.accent_soft
                                } else {
                                    theme.glass_recessed
                                })
                                .stroke(Stroke::new(
                                    1.0_f32,
                                    if active {
                                        theme.accent_border
                                    } else {
                                        theme.border
                                    },
                                ))
                                .rounding(Rounding::same(10.0)),
                            );
                            if btn.clicked() {
                                app.dsp = preset;
                                changed = true;
                            }
                        }
                    });

                    if changed {
                        let cmd = app.dsp.to_command();
                        app.send_cmd(cmd);
                    }

                    ui.add_space(12.0);
                    ui.horizontal(|ui| {
                        if ui.button("Reset Neutral").clicked() {
                            app.dsp = DspSettings::default();
                            let cmd = app.dsp.to_command();
                            app.send_cmd(cmd);
                            app.toast(ToastKind::Info, "Audio filters reset to neutral");
                        }
                        ui.with_layout(egui::Layout::right_to_left(egui::Align::Center), |ui| {
                            ui.label(
                                RichText::new("Saved to audio.conf")
                                    .size(11.0)
                                    .color(theme.success),
                            );
                        });
                    });
                },
            );
        });
    app.dsp_open &= open;
}

pub fn render_prefs_window(app: &mut LiteMusicApp, ctx: &egui::Context, theme: &ThemeTokens) {
    if !app.prefs_open {
        return;
    }

    let mut open = app.prefs_open;
    egui::Window::new("Preferences · Glass Studio")
        .id(egui::Id::new("prefs_studio_window"))
        .open(&mut open)
        .resizable(false)
        .collapsible(false)
        .title_bar(false)
        .default_width(520.0)
        .frame(egui::Frame::none())
        .show(ctx, |ui| {
            glass_frame(
                ui,
                18.0,
                Vec2::new(20.0, 18.0),
                GlassLevel::Elevated,
                theme,
                true,
                |ui| {
                    ui.set_min_width(480.0);
                    ui.horizontal(|ui| {
                        let (ir, _) = ui.allocate_exact_size(Vec2::splat(22.0), egui::Sense::hover());
                        paint_icon(
                            ui.painter(),
                            ir.center(),
                            16.0,
                            IconKind::Settings,
                            theme.accent,
                        );
                        ui.label(
                            RichText::new("Appearance & Studio Preferences")
                                .size(15.5)
                                .strong()
                                .color(theme.text),
                        );
                        ui.with_layout(egui::Layout::right_to_left(egui::Align::Center), |ui| {
                            if glass_icon_button(
                                ui,
                                Vec2::splat(24.0),
                                IconKind::Close,
                                theme,
                                false,
                                false,
                                "Close (Esc)",
                            )
                            .clicked()
                            {
                                app.prefs_open = false;
                            }
                        });
                    });

                    ui.add_space(12.0);
                    ui.label(
                        RichText::new("LIQUID GLASS PALETTE")
                            .size(10.5)
                            .strong()
                            .color(theme.text_faint),
                    );
                    ui.add_space(6.0);

                    ui.horizontal_wrapped(|ui| {
                        for id in ThemeId::ALL {
                            let preview = ThemeTokens::for_id(id);
                            let selected = app.config.theme == id;
                            let card_size = Vec2::new(150.0, 62.0);
                            let (rect, resp) =
                                ui.allocate_exact_size(card_size, egui::Sense::click());
                            if resp.clicked() {
                                app.config.theme = id;
                                app.config.save();
                            }

                            let bg = if selected {
                                theme.accent_soft
                            } else if resp.hovered() {
                                theme.glass_elevated
                            } else {
                                theme.glass_recessed
                            };
                            let border = if selected {
                                theme.accent_border
                            } else if resp.hovered() {
                                theme.border_strong
                            } else {
                                theme.border
                            };

                            ui.painter().rect_filled(rect, Rounding::same(12.0), bg);
                            ui.painter().rect_stroke(
                                rect,
                                Rounding::same(12.0),
                                Stroke::new(1.0_f32, border),
                            );

                            ui.allocate_new_ui(
                                egui::UiBuilder::new().max_rect(rect.shrink2(Vec2::new(10.0, 8.0))),
                                |ui| {
                                    ui.horizontal(|ui| {
                                        // Mini swatch dot pair
                                        let (sr, _) = ui.allocate_exact_size(
                                            Vec2::new(22.0, 14.0),
                                            egui::Sense::hover(),
                                        );
                                        ui.painter().circle_filled(
                                            sr.left_center() + Vec2::new(6.0, 0.0),
                                            6.0,
                                            preview.bg_top,
                                        );
                                        ui.painter().circle_stroke(
                                            sr.left_center() + Vec2::new(6.0, 0.0),
                                            6.0,
                                            Stroke::new(1.0_f32, theme.border_strong),
                                        );
                                        ui.painter().circle_filled(
                                            sr.left_center() + Vec2::new(15.0, 0.0),
                                            5.5,
                                            preview.accent,
                                        );
                                        ui.label(
                                            RichText::new(id.name())
                                                .size(12.5)
                                                .strong()
                                                .color(if selected {
                                                    theme.accent
                                                } else {
                                                    theme.text
                                                }),
                                        );
                                    });
                                    ui.label(
                                        RichText::new(id.subtitle())
                                            .size(10.5)
                                            .color(theme.text_dim),
                                    );
                                },
                            );
                        }
                    });

                    ui.add_space(14.0);
                    ui.label(
                        RichText::new("BEHAVIOR & MATERIALITY")
                            .size(10.5)
                            .strong()
                            .color(theme.text_faint),
                    );
                    ui.add_space(6.0);

                    let mut config_changed = false;
                    config_changed |= ui
                        .checkbox(
                            &mut app.config.dynamic_artwork_tint,
                            RichText::new("Adaptive ambient glass tint from album artwork").size(13.0),
                        )
                        .changed();
                    config_changed |= ui
                        .checkbox(
                            &mut app.config.compact_density,
                            RichText::new("Compact row density for dense track catalogs").size(13.0),
                        )
                        .changed();
                    config_changed |= ui
                        .checkbox(
                            &mut app.config.reduce_motion,
                            RichText::new("Reduce spring & equalizer animations").size(13.0),
                        )
                        .changed();

                    if config_changed {
                        app.config.save();
                    }

                    ui.add_space(14.0);
                    glass_frame(
                        ui,
                        10.0,
                        Vec2::new(12.0, 8.0),
                        GlassLevel::Recessed,
                        theme,
                        false,
                        |ui| {
                            ui.horizontal(|ui| {
                                ui.label(
                                    RichText::new("Daemon:")
                                        .size(11.0)
                                        .strong()
                                        .color(theme.text_dim),
                                );
                                ui.add(
                                    egui::Label::new(
                                        RichText::new(app.daemon.daemon_path_display())
                                            .size(11.0)
                                            .monospace()
                                            .color(theme.text_faint),
                                    )
                                    .truncate(),
                                );
                            });
                        },
                    );
                },
            );
        });

    app.prefs_open &= open;
}

pub fn render_toasts(app: &mut LiteMusicApp, ctx: &egui::Context, theme: &ThemeTokens) {
    let now = std::time::Instant::now();
    app.toasts
        .retain(|t| now.duration_since(t.created) < Duration::from_secs(4));

    for (i, toast) in app.toasts.iter().enumerate() {
        let accent = match toast.kind {
            ToastKind::Info => theme.accent,
            ToastKind::Success => theme.success,
            ToastKind::Error => theme.danger,
        };
        let icon = match toast.kind {
            ToastKind::Info => IconKind::Info,
            ToastKind::Success => IconKind::Check,
            ToastKind::Error => IconKind::Alert,
        };

        egui::Area::new(egui::Id::new(("studio_toast", i)))
            .anchor(
                egui::Align2::RIGHT_BOTTOM,
                Vec2::new(-20.0, -96.0 - (i as f32) * 52.0),
            )
            .order(egui::Order::Foreground)
            .show(ctx, |ui| {
                let frame = egui::Frame::none().inner_margin(Vec2::new(14.0, 9.0));
                let mut prepared = frame.begin(ui);
                prepared.content_ui.horizontal(|ui| {
                    let (ir, _) = ui.allocate_exact_size(Vec2::splat(16.0), egui::Sense::hover());
                    paint_icon(ui.painter(), ir.center(), 14.0, icon, accent);
                    ui.add_space(4.0);
                    ui.label(
                        RichText::new(&toast.message)
                            .size(12.5)
                            .color(theme.text),
                    );
                });
                let rect = prepared.content_ui.min_rect().expand2(Vec2::new(14.0, 9.0));
                paint_glass_panel(ui.painter(), rect, 12.0, GlassLevel::Elevated, theme, false);
                ui.painter().rect_stroke(
                    rect,
                    Rounding::same(12.0),
                    Stroke::new(1.0_f32, with_alpha(accent, 145)),
                );
                prepared.end(ui);
            });
    }
}
