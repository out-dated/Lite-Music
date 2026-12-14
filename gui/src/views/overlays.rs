//! Floating liquid-glass DSP Audio FX popover, Theme Studio preferences, and toast stack.

use std::time::Duration;

use eframe::egui::{self, Color32, Pos2, Rect, RichText, Rounding, Stroke, Vec2};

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
        .default_width(620.0)
        .frame(egui::Frame::none())
        .show(ctx, |ui| {
            solid_glass_frame(ui, 18.0, Vec2::new(20.0, 18.0), theme, |ui| {
                ui.set_min_width(580.0);

                // -------- Header --------
                ui.horizontal(|ui| {
                    let (ir, _) = ui.allocate_exact_size(Vec2::splat(22.0), egui::Sense::hover());
                    paint_icon(ui.painter(), ir.center(), 16.0, IconKind::Settings, theme.accent);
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

                ui.add_space(14.0);

                // -------- Quick light / dark switch --------
                section_label(ui, theme, "LOOK");
                ui.add_space(6.0);
                ui.horizontal(|ui| {
                    let light = app.config.theme.is_light();
                    let dark_clicked = seg_button(ui, theme, "Dark glass", !light);
                    let light_clicked = seg_button(ui, theme, "White frost", light);
                    if dark_clicked && light {
                        app.config.theme = app.config.theme.counterpart();
                        app.config.save();
                    }
                    if light_clicked && !light {
                        app.config.theme = ThemeId::Frost;
                        app.config.save();
                    }
                });
                ui.add_space(6.0);
                ui.label(
                    RichText::new("Every palette has a dark and a frosted variant. Pick one below.")
                        .size(11.0)
                        .color(theme.text_dim),
                );

                ui.add_space(14.0);

                // -------- Theme cards, two even columns --------
                section_label(ui, theme, "LIQUID GLASS PALETTE");
                ui.add_space(6.0);
                let gap = 10.0;
                let col_w = ((ui.available_width() - gap) / 2.0).max(160.0);
                for row in ThemeId::ALL.chunks(2) {
                    ui.horizontal(|ui| {
                        ui.spacing_mut().item_spacing.x = gap;
                        for id in row {
                            theme_card(app, ui, theme, *id, col_w, 58.0);
                        }
                    });
                    ui.add_space(8.0);
                }

                ui.add_space(6.0);

                // -------- Behavior toggles, one even row each --------
                section_label(ui, theme, "BEHAVIOR");
                ui.add_space(6.0);
                let mut changed = false;
                changed |= toggle_row(
                    ui,
                    theme,
                    &mut app.config.dynamic_artwork_tint,
                    "Adaptive ambient tint",
                    "Glass colour follows the album artwork",
                );
                ui.add_space(6.0);
                changed |= toggle_row(
                    ui,
                    theme,
                    &mut app.config.feed_enabled,
                    "For You feed",
                    "Suggest songs from what you played last",
                );
                ui.add_space(6.0);
                changed |= toggle_row(
                    ui,
                    theme,
                    &mut app.config.compact_density,
                    "Compact density",
                    "Tighter rows for long track lists",
                );
                ui.add_space(6.0);
                changed |= toggle_row(
                    ui,
                    theme,
                    &mut app.config.reduce_motion,
                    "Reduce motion",
                    "Less spring and equalizer animation",
                );
                if changed {
                    app.config.save();
                }

                ui.add_space(14.0);

                // -------- Local music folder --------
                section_label(ui, theme, "LOCAL MUSIC FOLDER");
                ui.add_space(6.0);
                egui::Frame::none()
                    .inner_margin(egui::Margin::symmetric(12.0, 10.0))
                    .fill(theme.glass_recessed)
                    .stroke(Stroke::new(1.0_f32, theme.border))
                    .rounding(Rounding::same(10.0))
                    .show(ui, |ui| {
                        ui.horizontal(|ui| {
                            let path = app
                                .config
                                .music_folder
                                .clone()
                                .unwrap_or_else(|| "No folder selected".to_string());
                            ui.add(
                                egui::Label::new(
                                    RichText::new(path)
                                        .size(11.5)
                                        .monospace()
                                        .color(theme.text_dim),
                                )
                                .truncate(),
                            );
                            ui.with_layout(
                                egui::Layout::right_to_left(egui::Align::Center),
                                |ui| {
                                    if small_button(ui, theme, "Choose Folder…") {
                                        if app.choose_music_folder(ctx).is_some() {
                                            app.toast(
                                                crate::model::ToastKind::Success,
                                                format!(
                                                    "Loaded {} local tracks",
                                                    app.local_tracks.len()
                                                ),
                                            );
                                        }
                                    }
                                    if small_button(ui, theme, "Rescan") {
                                        app.scan_local_folder(ctx);
                                    }
                                },
                            );
                        });
                        ui.add_space(4.0);
                        let status = match app.local_state {
                            crate::model::SearchState::Ready => format!(
                                "{} audio files ready in the stage",
                                app.local_tracks.len()
                            ),
                            crate::model::SearchState::Loading => "Scanning folder…".to_string(),
                            crate::model::SearchState::Error => {
                                "No audio files found. Try another folder.".to_string()
                            }
                            crate::model::SearchState::Idle => {
                                "Add a folder to play your own files".to_string()
                            }
                        };
                        ui.label(RichText::new(status).size(11.0).color(theme.text_faint));
                    });

                ui.add_space(14.0);

                // -------- Server --------
                section_label(ui, theme, "ENGINE");
                ui.add_space(6.0);
                ui.horizontal(|ui| {
                    ui.label(
                        RichText::new("Server")
                            .size(11.0)
                            .strong()
                            .color(theme.text_dim),
                    );
                    ui.add(
                        egui::Label::new(
                            RichText::new(crate::daemon::SERVER_ADDR)
                                .size(11.0)
                                .monospace()
                                .color(theme.text_faint),
                        )
                        .truncate(),
                    );
                });
            });
        });

    app.prefs_open &= open;
}

/// A frosted panel that stays readable on top of any window behind it: an
/// almost solid base, then the normal glass sheen and rim.
fn solid_glass_frame(
    ui: &mut egui::Ui,
    rounding: f32,
    padding: Vec2,
    theme: &ThemeTokens,
    add_contents: impl FnOnce(&mut egui::Ui),
) {
    let bg_slot = ui.painter().add(egui::Shape::Noop);
    let frame = egui::Frame::none().inner_margin(egui::Margin::symmetric(padding.x, padding.y));
    let mut prepared = frame.begin(ui);
    add_contents(&mut prepared.content_ui);
    let rect = prepared.content_ui.min_rect().expand2(padding);

    let base = if theme.dark {
        with_alpha(theme.bg_bottom, 244)
    } else {
        with_alpha(Color32::from_rgb(250, 252, 255), 248)
    };
    let mut shapes = vec![egui::Shape::rect_filled(
        rect,
        Rounding::same(rounding),
        base,
    )];
    shapes.extend(crate::glass::build_glass_shapes(
        rect,
        rounding,
        GlassLevel::Elevated,
        theme,
        false,
    ));
    ui.painter().set(bg_slot, egui::Shape::Vec(shapes));
    prepared.end(ui);
}

fn section_label(ui: &mut egui::Ui, theme: &ThemeTokens, text: &str) {
    ui.label(
        RichText::new(text)
            .size(10.5)
            .strong()
            .color(theme.text_faint),
    );
}

/// Segmented pill button used by the dark / frost switch.
fn seg_button(ui: &mut egui::Ui, theme: &ThemeTokens, label: &str, active: bool) -> bool {
    let text = RichText::new(label)
        .size(12.0)
        .strong()
        .color(if active { theme.accent } else { theme.text_dim });
    ui.add(
        egui::Button::new(text)
            .fill(if active {
                theme.accent_soft
            } else {
                theme.glass_recessed
            })
            .stroke(Stroke::new(
                1.0_f32,
                if active { theme.accent_border } else { theme.border },
            ))
            .rounding(Rounding::same(9.0)),
    )
    .clicked()
}

fn small_button(ui: &mut egui::Ui, theme: &ThemeTokens, label: &str) -> bool {
    ui.add(
        egui::Button::new(RichText::new(label).size(11.5).color(theme.text))
            .fill(theme.glass_elevated)
            .stroke(Stroke::new(1.0_f32, theme.border_strong))
            .rounding(Rounding::same(8.0)),
    )
    .clicked()
}

/// One full-width setting row with a switch on the right. Returns true when
/// the user changed the value.
fn toggle_row(
    ui: &mut egui::Ui,
    theme: &ThemeTokens,
    value: &mut bool,
    title: &str,
    hint: &str,
) -> bool {
    let width = ui.available_width();
    let (rect, resp) = ui.allocate_exact_size(Vec2::new(width, 46.0), egui::Sense::click());
    let mut changed = false;
    if resp.clicked() {
        *value = !*value;
        changed = true;
    }

    let bg = if resp.hovered() {
        with_alpha(theme.accent_soft, 90)
    } else {
        theme.glass_recessed
    };
    ui.painter().rect_filled(rect, Rounding::same(10.0), bg);
    ui.painter().rect_stroke(
        rect,
        Rounding::same(10.0),
        Stroke::new(
            1.0_f32,
            if resp.hovered() {
                theme.accent_border
            } else {
                theme.border
            },
        ),
    );

    // Switch on the right edge
    let track = Rect::from_center_size(
        Pos2::new(rect.right() - 34.0, rect.center().y),
        Vec2::new(34.0, 18.0),
    );
    ui.painter().rect_filled(
        track,
        Rounding::same(9.0),
        if *value {
            theme.accent_soft
        } else {
            with_alpha(theme.border, 60)
        },
    );
    ui.painter().rect_stroke(
        track,
        Rounding::same(9.0),
        Stroke::new(
            1.0_f32,
            if *value {
                theme.accent_border
            } else {
                theme.border
            },
        ),
    );
    let knob_x = if *value {
        track.right() - 9.0
    } else {
        track.left() + 9.0
    };
    ui.painter().circle_filled(
        Pos2::new(knob_x, track.center().y),
        6.5,
        if *value { theme.accent } else { theme.text_faint },
    );

    ui.allocate_new_ui(
        egui::UiBuilder::new().max_rect(rect.shrink2(Vec2::new(12.0, 6.0))),
        |ui| {
            ui.vertical(|ui| {
                ui.add(
                    egui::Label::new(
                        RichText::new(title)
                            .size(12.5)
                            .strong()
                            .color(theme.text),
                    )
                    .truncate(),
                );
                ui.add(
                    egui::Label::new(RichText::new(hint).size(10.5).color(theme.text_dim))
                        .truncate(),
                );
            });
        },
    );

    changed
}

/// One theme card with a fixed width, so all cards line up in the grid.
fn theme_card(
    app: &mut LiteMusicApp,
    ui: &mut egui::Ui,
    theme: &ThemeTokens,
    id: ThemeId,
    width: f32,
    height: f32,
) {
    let preview = ThemeTokens::for_id(id);
    let selected = app.config.theme == id;
    let (rect, resp) = ui.allocate_exact_size(Vec2::new(width, height), egui::Sense::click());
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
    ui.painter()
        .rect_stroke(rect, Rounding::same(12.0), Stroke::new(1.0_f32, border));

    ui.allocate_new_ui(
        egui::UiBuilder::new()
            .max_rect(rect.shrink2(Vec2::new(10.0, 8.0)))
            .layout(egui::Layout::left_to_right(egui::Align::Center)),
        |ui| {
            ui.set_clip_rect(rect.shrink(2.0));
            let (sr, _) = ui.allocate_exact_size(Vec2::new(24.0, 16.0), egui::Sense::hover());
            ui.painter()
                .circle_filled(sr.left_center() + Vec2::new(7.0, 0.0), 6.5, preview.bg_top);
            ui.painter().circle_stroke(
                sr.left_center() + Vec2::new(7.0, 0.0),
                6.5,
                Stroke::new(1.0_f32, theme.border_strong),
            );
            ui.painter()
                .circle_filled(sr.left_center() + Vec2::new(17.0, 0.0), 6.0, preview.accent);
            ui.add_space(4.0);
            ui.vertical(|ui| {
                ui.set_max_width((width - 52.0).max(60.0));
                ui.add(
                    egui::Label::new(
                        RichText::new(id.name())
                            .size(12.5)
                            .strong()
                            .color(if selected { theme.accent } else { theme.text }),
                    )
                    .truncate(),
                );
                ui.add(
                    egui::Label::new(RichText::new(id.subtitle()).size(10.5).color(theme.text_dim))
                        .truncate(),
                );
            });
        },
    );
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
