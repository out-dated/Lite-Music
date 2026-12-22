//! Floating liquid-glass DSP Audio FX popover, Theme Studio preferences, and toast stack.

use std::time::Duration;

use eframe::egui::{self, Color32, Pos2, Rect, RichText, Rounding, Stroke, Vec2};

use crate::app::LiteMusicApp;
use crate::glass::{
    glass_frame, glass_icon_button, paint_badge, paint_glass_panel, paint_icon, GlassLevel,
    IconKind,
};
use crate::daemon::DaemonCommand;
use crate::model::{DspSettings, SearchState, ToastKind};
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

/// Frosted lyrics panel. Timed lines follow the song; plain lines scroll.
pub fn render_lyrics_window(app: &mut LiteMusicApp, ctx: &egui::Context, theme: &ThemeTokens) {
    if !app.lyrics_open {
        return;
    }

    let mut open = app.lyrics_open;
    let mut close = false;

    egui::Window::new("Lyrics")
        .id(egui::Id::new("lyrics_window"))
        .open(&mut open)
        .resizable(true)
        .collapsible(false)
        .title_bar(false)
        .default_width(420.0)
        .default_size(Vec2::new(420.0, 520.0))
        .default_pos(Pos2::new(48.0, 132.0))
        .frame(egui::Frame::none())
        .show(ctx, |ui| {
            glass_frame(
                ui,
                20.0,
                Vec2::new(22.0, 18.0),
                GlassLevel::Elevated,
                theme,
                true,
                |ui| {
                    ui.set_min_width(376.0);
                    ui.set_max_width(520.0);

                    ui.horizontal(|ui| {
                        let (ir, _) =
                            ui.allocate_exact_size(Vec2::splat(20.0), egui::Sense::hover());
                        paint_icon(
                            ui.painter(),
                            ir.center(),
                            15.0,
                            IconKind::Waveform,
                            theme.accent,
                        );
                        ui.label(
                            RichText::new("LYRICS")
                                .size(10.5)
                                .strong()
                                .extra_letter_spacing(1.4)
                                .color(theme.text_faint),
                        );
                        ui.add_space(2.0);
                        let title = app
                            .current_track
                            .as_ref()
                            .map(|t| t.display_title().to_string())
                            .unwrap_or_else(|| "No track".to_string());
                        ui.add(
                            egui::Label::new(
                                RichText::new(title).size(13.0).strong().color(theme.text),
                            )
                            .truncate(),
                        );

                        ui.with_layout(
                            egui::Layout::right_to_left(egui::Align::Center),
                            |ui| {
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
                                    close = true;
                                }
                                if app.lyrics_state == SearchState::Ready && !app.lyrics.is_empty() {
                                    let tag = if app.lyrics_synced {
                                        "LRCLIB · synced"
                                    } else if app.lyrics_source.is_empty() {
                                        "Public API · plain"
                                    } else {
                                        "LRCLIB · plain"
                                    };
                                    paint_badge(
                                        ui,
                                        tag,
                                        if app.lyrics_synced {
                                            theme.accent
                                        } else {
                                            theme.text_dim
                                        },
                                        if app.lyrics_synced {
                                            theme.accent_soft
                                        } else {
                                            with_alpha(theme.glass_recessed, 140)
                                        },
                                        if app.lyrics_synced {
                                            theme.accent_border
                                        } else {
                                            theme.border
                                        },
                                        true,
                                    );
                                }
                            },
                        );
                    });

                    ui.add_space(10.0);
                    let divider = ui.available_rect_before_wrap();
                    ui.painter().line_segment(
                        [
                            Pos2::new(divider.left(), divider.top()),
                            Pos2::new(divider.right(), divider.top()),
                        ],
                        Stroke::new(1.0_f32, theme.border),
                    );
                    ui.add_space(6.0);

                    if app.lyrics_state == SearchState::Loading {
                        ui.add_space(54.0);
                        ui.vertical_centered(|ui| {
                            ui.spinner();
                            ui.add_space(12.0);
                            ui.label(
                                RichText::new("Looking up lyrics…")
                                    .size(13.0)
                                    .color(theme.text_dim),
                            );
                        });
                    } else if app.lyrics.is_empty() {
                        ui.add_space(40.0);
                        ui.vertical_centered(|ui| {
                            ui.label(
                                RichText::new("No lyrics for this track")
                                    .size(14.5)
                                    .strong()
                                    .color(theme.text),
                            );
                            ui.add_space(6.0);
                            ui.add(
                                egui::Label::new(
                                    RichText::new(
                                        "LRCLIB and lyrics.ovh have no match. Play another song, or try again later.",
                                    )
                                    .size(11.5)
                                    .color(theme.text_dim),
                                )
                                .wrap(),
                            );
                        });
                    } else {
                        let active = if app.lyrics_synced {
                            app.lyrics
                                .iter()
                                .rposition(|line| line.t >= 0 && line.t <= app.position_ms)
                        } else {
                            None
                        };
                        let active_idx = active.map(|i| i as i64).unwrap_or(-1);
                        let mut seek_to: Option<i64> = None;

                        ui.set_max_height(430.0);
                        egui::ScrollArea::vertical()
                            .id_salt("lyrics_scroll")
                            .auto_shrink([false, false])
                            .max_height(420.0)
                            .show(ui, |ui| {
                                ui.add_space(8.0);
                                for i in 0..app.lyrics.len() {
                                    let text = app.lyrics[i].text.clone();
                                    let stamp = app.lyrics[i].t;
                                    let is_active = Some(i) == active;
                                    let near = active
                                        .map(|a| i + 1 == a || i == a.saturating_sub(1))
                                        .unwrap_or(false);
                                    let color = if is_active {
                                        theme.accent
                                    } else if near {
                                        theme.text
                                    } else {
                                        theme.text_faint
                                    };
                                    let mut label = RichText::new(text)
                                        .size(if is_active { 18.5 } else { 15.0 })
                                        .color(color);
                                    if is_active {
                                        label = label.strong();
                                    }
                                    let resp = ui.add(
                                        egui::Label::new(label)
                                            .wrap()
                                            .sense(egui::Sense::click()),
                                    );
                                    if resp.clicked() && stamp >= 0 {
                                        seek_to = Some(stamp);
                                    }
                                    if is_active && app.lyrics_last_active != active_idx {
                                        resp.scroll_to_me(Some(egui::Align::Center));
                                    }
                                    let gap = if is_active { 13.0 } else { 8.0 };
                                    ui.add_space(gap);
                                }
                                ui.add_space(6.0);
                            });

                        if let Some(ms) = seek_to {
                            app.send_cmd(DaemonCommand::Seek { position_ms: ms });
                        }
                    }

                    if app.lyrics_last_active != active_marker(app) {
                        app.lyrics_last_active = active_marker(app);
                    }
                },
            );
        });

    app.lyrics_open &= open;
    if close {
        app.lyrics_open = false;
    }
}

/// Lyrics column painted inside the player page. It fills the rect that the
/// caller gives the ui and scrolls with the song.
pub fn lyrics_inline(app: &mut LiteMusicApp, ui: &mut egui::Ui, theme: &ThemeTokens) {
    let rect = ui.available_rect_before_wrap();
    if rect.height() < 90.0 || rect.width() < 120.0 {
        return;
    }
    paint_glass_panel(ui.painter(), rect, 22.0, GlassLevel::Base, theme, false);
    let inner = rect.shrink2(Vec2::new(20.0, 16.0));
    ui.allocate_new_ui(
        egui::UiBuilder::new()
            .max_rect(inner)
            .layout(egui::Layout::top_down(egui::Align::LEFT)),
        |ui| {
            ui.horizontal(|ui| {
                let (ir, _) = ui.allocate_exact_size(Vec2::splat(20.0), egui::Sense::hover());
                paint_icon(
                    ui.painter(),
                    ir.center(),
                    15.0,
                    IconKind::Waveform,
                    theme.accent,
                );
                ui.label(
                    RichText::new("LYRICS")
                        .size(10.5)
                        .strong()
                        .extra_letter_spacing(1.4)
                        .color(theme.text_faint),
                );
                ui.with_layout(egui::Layout::right_to_left(egui::Align::Center), |ui| {
                    if app.lyrics_state == SearchState::Ready && !app.lyrics.is_empty() {
                        let tag = if app.lyrics_synced {
                            "LRCLIB · synced"
                        } else {
                            "Public API · plain"
                        };
                        paint_badge(
                            ui,
                            tag,
                            if app.lyrics_synced {
                                theme.accent
                            } else {
                                theme.text_dim
                            },
                            if app.lyrics_synced {
                                theme.accent_soft
                            } else {
                                with_alpha(theme.glass_recessed, 140)
                            },
                            if app.lyrics_synced {
                                theme.accent_border
                            } else {
                                theme.border
                            },
                            true,
                        );
                    }
                });
            });

            ui.add_space(8.0);
            let divider = ui.available_rect_before_wrap();
            ui.painter().line_segment(
                [
                    Pos2::new(divider.left(), divider.top()),
                    Pos2::new(divider.right(), divider.top()),
                ],
                Stroke::new(1.0_f32, theme.border),
            );
            ui.add_space(6.0);
            lyrics_body(app, ui, theme, (inner.height() - 56.0).max(60.0));
        },
    );
}

/// Shared lyrics body: spinner, empty note, or the scrolling line list.
fn lyrics_body(app: &mut LiteMusicApp, ui: &mut egui::Ui, theme: &ThemeTokens, max_h: f32) {
    if app.lyrics_state == SearchState::Loading {
        ui.add_space((max_h * 0.3).clamp(16.0, 80.0));
        ui.vertical_centered(|ui| {
            ui.spinner();
            ui.add_space(12.0);
            ui.label(
                RichText::new("Looking up lyrics…")
                    .size(13.0)
                    .color(theme.text_dim),
            );
        });
        return;
    }
    if app.lyrics.is_empty() {
        ui.add_space((max_h * 0.2).clamp(12.0, 70.0));
        ui.vertical_centered(|ui| {
            ui.label(
                RichText::new("No lyrics for this track")
                    .size(14.5)
                    .strong()
                    .color(theme.text),
            );
            ui.add_space(6.0);
            ui.add(
                egui::Label::new(
                    RichText::new(
                        "LRCLIB and lyrics.ovh have no match. Play another song, or try again later.",
                    )
                    .size(11.5)
                    .color(theme.text_dim),
                )
                .wrap(),
            );
        });
        return;
    }

    let active = if app.lyrics_synced {
        app.lyrics
            .iter()
            .rposition(|line| line.t >= 0 && line.t <= app.position_ms)
    } else {
        None
    };
    let active_idx = active.map(|i| i as i64).unwrap_or(-1);
    let mut seek_to: Option<i64> = None;

    egui::ScrollArea::vertical()
        .id_salt("lyrics_scroll_inline")
        .auto_shrink([false, false])
        .max_height(max_h)
        .show(ui, |ui| {
            ui.add_space(8.0);
            for i in 0..app.lyrics.len() {
                let text = app.lyrics[i].text.clone();
                let stamp = app.lyrics[i].t;
                let is_active = Some(i) == active;
                let near = active
                    .map(|a| i + 1 == a || i == a.saturating_sub(1))
                    .unwrap_or(false);
                let color = if is_active {
                    theme.accent
                } else if near {
                    theme.text
                } else {
                    theme.text_faint
                };
                let mut label = RichText::new(text)
                    .size(if is_active { 19.0 } else { 15.0 })
                    .color(color);
                if is_active {
                    label = label.strong();
                }
                let resp = ui.add(
                    egui::Label::new(label)
                        .wrap()
                        .sense(egui::Sense::click()),
                );
                if resp.hovered() && !is_active {
                    ui.painter().rect_filled(
                        resp.rect.expand2(Vec2::new(6.0, 3.0)),
                        Rounding::same(8.0),
                        with_alpha(theme.glass_elevated, 60),
                    );
                }
                if resp.clicked() && stamp >= 0 {
                    seek_to = Some(stamp);
                }
                if is_active && app.lyrics_last_active != active_idx {
                    resp.scroll_to_me(Some(egui::Align::Center));
                }
                ui.add_space(if is_active { 13.0 } else { 8.0 });
            }
            ui.add_space(6.0);
        });

    if app.lyrics_last_active != active_idx {
        app.lyrics_last_active = active_idx;
    }
    if let Some(ms) = seek_to {
        app.send_cmd(DaemonCommand::Seek { position_ms: ms });
    }
}

fn active_marker(app: &LiteMusicApp) -> i64 {
    if !app.lyrics_synced || app.lyrics.is_empty() {
        return -1;
    }
    app.lyrics
        .iter()
        .rposition(|line| line.t >= 0 && line.t <= app.position_ms)
        .map(|i| i as i64)
        .unwrap_or(-1)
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
        .vscroll(true)
        .max_height(720.0)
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
                ui.add_space(6.0);
                changed |= toggle_row(
                    ui,
                    theme,
                    &mut app.config.window_blur,
                    "Native window blur",
                    "Blur the desktop behind the window. Needs a fast GPU.",
                );
                if changed {
                    app.config.save();
                }

                ui.add_space(14.0);

                // -------- Discord Rich Presence --------
                section_label(ui, theme, "DISCORD RICH PRESENCE");
                ui.add_space(6.0);
                let mut discord_on = app.discord_enabled;
                if toggle_row(
                    ui,
                    theme,
                    &mut discord_on,
                    "Show what you play on Discord",
                    "Uses the Discord desktop app",
                ) {
                    app.discord_enabled = discord_on;
                    let id = app.discord_id_edit.trim().to_string();
                    app.discord_id_edit = id.clone();
                    app.discord_id_dirty = false;
                    let _ = app.daemon.send(DaemonCommand::Discord {
                        enabled: discord_on,
                        client_id: id,
                    });
                }
                ui.add_space(6.0);
                ui.horizontal(|ui| {
                    let field = ui.add(
                        egui::TextEdit::singleline(&mut app.discord_id_edit)
                            .hint_text("Discord Application ID")
                            .desired_width((ui.available_width() - 76.0).max(120.0)),
                    );
                    if field.changed() {
                        app.discord_id_dirty = true;
                    }
                    let enter = field.lost_focus()
                        && ui.input(|i| i.key_pressed(egui::Key::Enter));
                    let apply = small_button(ui, theme, "Apply").clicked() || enter;
                    if apply {
                        let id = app.discord_id_edit.trim().to_string();
                        app.discord_id_edit = id.clone();
                        app.discord_id_dirty = false;
                        let _ = app.daemon.send(DaemonCommand::Discord {
                            enabled: app.discord_enabled,
                            client_id: id,
                        });
                    }
                });
                ui.add_space(4.0);
                let (discord_status, discord_color) = if !app.discord_enabled {
                    ("Off".to_string(), theme.text_faint)
                } else if app.discord_client_id.trim().is_empty() {
                    (
                        "Create an app at discord.com/developers/applications and paste its Application ID."
                            .to_string(),
                        theme.text_dim,
                    )
                } else if app.discord_connected {
                    ("Connected to Discord".to_string(), theme.success)
                } else {
                    (
                        "Waiting for the Discord desktop app".to_string(),
                        theme.text_dim,
                    )
                };
                ui.label(
                    RichText::new(discord_status)
                        .size(10.5)
                        .color(discord_color),
                );

                ui.add_space(14.0);

                // -------- Sleep timer --------
                section_label(ui, theme, "SLEEP TIMER");
                ui.add_space(6.0);
                ui.horizontal(|ui| {
                    let active_minutes = app.sleep_until.and_then(|until| {
                        until.checked_duration_since(std::time::Instant::now())
                            .map(|left| (left.as_secs() + 59) / 60)
                    });
                    for (label, minutes) in [("Off", 0_u32), ("15m", 15), ("30m", 30), ("60m", 60)] {
                        let is_on = if minutes == 0 {
                            app.sleep_until.is_none()
                        } else {
                            app.sleep_minutes == minutes
                        };
                        if seg_button(ui, theme, label, is_on) {
                            app.set_sleep_timer(minutes);
                        }
                    }
                    if let Some(left) = active_minutes {
                        ui.add_space(4.0);
                        ui.label(
                            RichText::new(format!("Pauses in {left} min"))
                                .size(11.0)
                                .color(theme.text_faint),
                        );
                    }
                });

                ui.add_space(10.0);
                ui.label(
                    RichText::new("Shortcuts:  Space play/pause  ·  N next  ·  P previous  ·  M mute  ·  H home/player  ·  / search")
                        .size(10.5)
                        .color(theme.text_faint),
                );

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
