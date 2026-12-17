//! Bottom floating liquid-glass transport console with artwork mini-card,
//! vector playback controls, interactive seek scrub bar, and volume control.

use eframe::egui::{self, RichText, Vec2};

use crate::app::LiteMusicApp;
use crate::daemon::DaemonCommand;
use crate::glass::{glass_frame, glass_icon_button, scrub_bar, GlassLevel, IconKind};
use crate::model::{format_time_ms, PlaybackStatus};
use crate::theme::ThemeTokens;

pub fn render(app: &mut LiteMusicApp, ctx: &egui::Context, theme: &ThemeTokens) {
    egui::TopBottomPanel::bottom("studio_player_bar")
        .frame(egui::Frame::none().inner_margin(egui::Margin {
            left: 16.0,
            right: 16.0,
            top: 8.0,
            bottom: 12.0,
        }))
        .show_separator_line(false)
        .show(ctx, |ui| {
            glass_frame(
                ui,
                18.0,
                Vec2::new(16.0, 10.0),
                GlassLevel::Elevated,
                theme,
                app.status == PlaybackStatus::Playing || app.status == PlaybackStatus::Loading,
                |ui| {
                    let total_w = ui.available_width();
                    ui.set_min_width(total_w);
                    let left_w = (total_w * 0.28).clamp(210.0, 320.0);
                    let right_w = (total_w * 0.21).clamp(175.0, 235.0);
                    let center_w = (total_w - left_w - right_w - 28.0).max(240.0);

                    ui.horizontal(|ui| {
                        // Left: Artwork mini-card & active track identity
                        ui.allocate_ui_with_layout(
                            Vec2::new(left_w, 54.0),
                            egui::Layout::left_to_right(egui::Align::Center),
                            |ui| {
                                let (art_rect, _) = ui.allocate_exact_size(
                                    Vec2::splat(48.0),
                                    egui::Sense::hover(),
                                );
                                // Lend the track for the draw: no clone per frame.
                                let track_held = app.current_track.take();
                                app.media.paint_track_artwork(
                                    ui,
                                    art_rect,
                                    10.0,
                                    track_held.as_ref(),
                                    theme,
                                    false,
                                );

                                ui.add_space(10.0);

                                ui.vertical(|ui| {
                                    ui.set_max_width((left_w - 64.0).max(120.0));
                                    if let Some(track) = &track_held {
                                        ui.add(
                                            egui::Label::new(
                                                RichText::new(track.display_title())
                                                    .size(13.5)
                                                    .strong()
                                                    .color(theme.text),
                                            )
                                            .truncate(),
                                        );
                                        let sub = if app.status == PlaybackStatus::Loading {
                                            "Resolving stream…".to_string()
                                        } else if let Some(album) = track.display_album() {
                                            format!("{} · {}", track.display_artists(), album)
                                        } else {
                                            track.display_artists().to_string()
                                        };
                                        ui.add(
                                            egui::Label::new(
                                                RichText::new(sub).size(11.5).color(
                                                    if app.status == PlaybackStatus::Loading {
                                                        theme.accent
                                                    } else {
                                                        theme.text_dim
                                                    },
                                                ),
                                            )
                                            .truncate(),
                                        );
                                    } else {
                                        ui.label(
                                            RichText::new("No track active")
                                                .size(13.0)
                                                .strong()
                                                .color(theme.text),
                                        );
                                        ui.label(
                                            RichText::new("Press / to search & play")
                                                .size(11.5)
                                                .color(theme.text_dim),
                                        );
                                    }
                                });
                                app.current_track = track_held;
                            },
                        );

                        ui.add_space(12.0);

                        // Center: Transport controls + custom scrub bar
                        ui.allocate_ui_with_layout(
                            Vec2::new(center_w, 56.0),
                            egui::Layout::top_down(egui::Align::Center),
                            |ui| {
                                ui.horizontal(|ui| {
                                    let row_w = 30.0 + 8.0 + 38.0 + 8.0 + 30.0 + 8.0 + 28.0;
                                    let pad = ((center_w - row_w) * 0.5).max(0.0);
                                    ui.add_space(pad);

                                    if glass_icon_button(
                                        ui,
                                        Vec2::splat(30.0),
                                        IconKind::Prev,
                                        theme,
                                        false,
                                        false,
                                        "Previous Track",
                                    )
                                    .clicked()
                                    {
                                        app.send_cmd(DaemonCommand::Prev);
                                    }

                                    if app.status == PlaybackStatus::Loading {
                                        let (spin_rect, _) = ui.allocate_exact_size(
                                            Vec2::splat(38.0),
                                            egui::Sense::hover(),
                                        );
                                        ui.painter().circle_filled(
                                            spin_rect.center(),
                                            19.0,
                                            theme.accent_soft,
                                        );
                                        ui.painter().circle_stroke(
                                            spin_rect.center(),
                                            19.0,
                                            egui::Stroke::new(1.0_f32, theme.accent_border),
                                        );
                                        ui.allocate_new_ui(
                                            egui::UiBuilder::new().max_rect(spin_rect.shrink(9.0)),
                                            |ui| {
                                                ui.spinner();
                                            },
                                        );
                                    } else {
                                        let play_icon = if app.status == PlaybackStatus::Playing {
                                            IconKind::Pause
                                        } else {
                                            IconKind::Play
                                        };
                                        if glass_icon_button(
                                            ui,
                                            Vec2::splat(38.0),
                                            play_icon,
                                            theme,
                                            app.status == PlaybackStatus::Playing,
                                            true,
                                            "Play / Pause (Space)",
                                        )
                                        .clicked()
                                        {
                                            app.send_cmd(DaemonCommand::Toggle);
                                        }
                                    }

                                    if glass_icon_button(
                                        ui,
                                        Vec2::splat(30.0),
                                        IconKind::Next,
                                        theme,
                                        false,
                                        false,
                                        "Next Track",
                                    )
                                    .clicked()
                                    {
                                        app.send_cmd(DaemonCommand::Next);
                                    }

                                    if glass_icon_button(
                                        ui,
                                        Vec2::splat(28.0),
                                        IconKind::Stop,
                                        theme,
                                        false,
                                        false,
                                        "Stop Playback",
                                    )
                                    .clicked()
                                    {
                                        app.send_cmd(DaemonCommand::Stop);
                                    }
                                });

                                ui.add_space(2.0);

                                // Scrub row
                                ui.horizontal(|ui| {
                                    let elapsed = format_time_ms(app.position_ms);
                                    let total = format_time_ms(app.duration_ms);
                                    ui.label(
                                        RichText::new(elapsed)
                                            .size(11.0)
                                            .monospace()
                                            .color(theme.text_dim),
                                    );

                                    let bar_w = (center_w - 94.0).max(80.0);
                                    let frac = if app.duration_ms > 0 {
                                        (app.position_ms as f32 / app.duration_ms as f32)
                                            .clamp(0.0, 1.0)
                                    } else {
                                        0.0
                                    };
                                    let has_duration = app.duration_ms > 0;
                                    let (resp, new_frac) = scrub_bar(
                                        ui,
                                        "main_seek",
                                        bar_w,
                                        16.0,
                                        frac,
                                        theme,
                                        has_duration,
                                    );
                                    if has_duration && resp.hovered() {
                                        if let Some(pos) = ui.ctx().pointer_hover_pos() {
                                            let preview_frac = ((pos.x - resp.rect.left())
                                                / resp.rect.width())
                                            .clamp(0.0, 1.0);
                                            let preview_ms =
                                                (preview_frac * app.duration_ms as f32) as i64;
                                            resp.on_hover_text(format_time_ms(preview_ms));
                                        }
                                    }
                                    if let Some(f) = new_frac {
                                        let target_ms = (f * app.duration_ms as f32).round() as i64;
                                        app.position_ms = target_ms;
                                        app.send_cmd(DaemonCommand::Seek {
                                            position_ms: target_ms,
                                        });
                                    }

                                    ui.label(
                                        RichText::new(total)
                                            .size(11.0)
                                            .monospace()
                                            .color(theme.text_dim),
                                    );
                                });
                            },
                        );

                        ui.add_space(12.0);

                        // Right: Volume control + FX trigger
                        ui.allocate_ui_with_layout(
                            Vec2::new(right_w, 54.0),
                            egui::Layout::right_to_left(egui::Align::Center),
                            |ui| {
                                let dsp_active = !app.dsp.is_neutral();
                                if glass_icon_button(
                                    ui,
                                    Vec2::splat(30.0),
                                    IconKind::Dsp,
                                    theme,
                                    app.dsp_open || dsp_active,
                                    false,
                                    "Audio FX / DSP",
                                )
                                .clicked()
                                {
                                    app.dsp_open = !app.dsp_open;
                                }

                                ui.add_space(6.0);

                                let vol_pct = app.volume.clamp(0, 100);
                                ui.label(
                                    RichText::new(format!("{vol_pct}%"))
                                        .size(11.0)
                                        .monospace()
                                        .color(theme.text_dim),
                                );

                                let slider_w = (right_w - 114.0).clamp(56.0, 100.0);
                                let (_resp, new_vol_frac) = scrub_bar(
                                    ui,
                                    "volume_bar",
                                    slider_w,
                                    18.0,
                                    vol_pct as f32 / 100.0,
                                    theme,
                                    true,
                                );
                                if let Some(vf) = new_vol_frac {
                                    let vol = (vf * 100.0).round() as i32;
                                    app.volume = vol;
                                    app.send_cmd(DaemonCommand::Volume { volume: vol });
                                }

                                if glass_icon_button(
                                    ui,
                                    Vec2::splat(28.0),
                                    IconKind::Volume(vol_pct as u8),
                                    theme,
                                    vol_pct == 0,
                                    false,
                                    if vol_pct == 0 { "Unmute" } else { "Mute" },
                                )
                                .clicked()
                                {
                                    let next_vol = if vol_pct == 0 {
                                        app.unmuted_volume.max(25)
                                    } else {
                                        app.unmuted_volume = vol_pct;
                                        0
                                    };
                                    app.volume = next_vol;
                                    app.send_cmd(DaemonCommand::Volume { volume: next_vol });
                                }
                            },
                        );
                    });
                },
            );
        });
}
