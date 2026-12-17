//! Collapsible right liquid-glass queue drawer showing automix radio and playback order.

use eframe::egui::{self, RichText, Rounding, Stroke, Vec2};

use crate::app::LiteMusicApp;
use crate::daemon::DaemonCommand;
use crate::glass::{
    glass_frame, glass_icon_button, paint_badge, paint_equalizer_bars, paint_glass_panel,
    paint_icon, GlassLevel, IconKind,
};
use crate::model::{format_time_ms, total_duration_ms, PlaybackStatus};
use crate::theme::{with_alpha, ThemeTokens};

pub fn render(app: &mut LiteMusicApp, ctx: &egui::Context, theme: &ThemeTokens) {
    if !app.config.queue_open {
        return;
    }

    egui::SidePanel::right("studio_queue_panel")
        .resizable(true)
        .default_width(316.0)
        .min_width(260.0)
        .max_width(400.0)
        .frame(egui::Frame::none().inner_margin(egui::Margin {
            left: 6.0,
            right: 16.0,
            top: 2.0,
            bottom: 2.0,
        }))
        .show_separator_line(false)
        .show(ctx, |ui| {
            let panel_rect = ui.available_rect_before_wrap();
            paint_glass_panel(ui.painter(), panel_rect, 18.0, GlassLevel::Base, theme, false);

            ui.allocate_new_ui(
                egui::UiBuilder::new().max_rect(panel_rect.shrink2(Vec2::new(12.0, 12.0))),
                |ui| {
                    // Header
                    ui.horizontal(|ui| {
                        let (ir, _) = ui.allocate_exact_size(Vec2::splat(20.0), egui::Sense::hover());
                        paint_icon(
                            ui.painter(),
                            ir.center(),
                            15.0,
                            IconKind::Queue,
                            theme.accent,
                        );
                        ui.add_space(2.0);
                        ui.label(
                            RichText::new("Up Next")
                                .size(15.0)
                                .strong()
                                .color(theme.text),
                        );

                        ui.with_layout(egui::Layout::right_to_left(egui::Align::Center), |ui| {
                            if glass_icon_button(
                                ui,
                                Vec2::splat(26.0),
                                IconKind::Close,
                                theme,
                                false,
                                false,
                                "Close Queue",
                            )
                            .clicked()
                            {
                                app.config.queue_open = false;
                                app.config.save();
                            }
                        });
                    });

                    ui.add_space(6.0);

                    if app.queue.is_empty() {
                        ui.add_space(36.0);
                        glass_frame(
                            ui,
                            14.0,
                            Vec2::new(14.0, 18.0),
                            GlassLevel::Recessed,
                            theme,
                            false,
                            |ui| {
                                ui.vertical_centered(|ui| {
                                    let (icon_r, _) = ui.allocate_exact_size(
                                        Vec2::splat(36.0),
                                        egui::Sense::hover(),
                                    );
                                    paint_icon(
                                        ui.painter(),
                                        icon_r.center(),
                                        26.0,
                                        IconKind::Radio,
                                        theme.text_faint,
                                    );
                                    ui.add_space(8.0);
                                    ui.label(
                                        RichText::new("Queue is empty")
                                            .size(13.5)
                                            .strong()
                                            .color(theme.text_dim),
                                    );
                                    ui.add_space(4.0);
                                    ui.label(
                                        RichText::new(
                                            "Play any track to populate its InnerTube radio mix.",
                                        )
                                        .size(11.5)
                                        .color(theme.text_faint),
                                    );
                                });
                            },
                        );
                        return;
                    }

                    // Telemetry summary strip
                    let total_dur = format_time_ms(total_duration_ms(&app.queue));
                    ui.horizontal(|ui| {
                        paint_badge(
                            ui,
                            &format!("{} TRACKS", app.queue.len()),
                            theme.text_dim,
                            theme.glass_recessed,
                            theme.border,
                            true,
                        );
                        paint_badge(
                            ui,
                            &format!("NOW #{}", app.queue_index + 1),
                            theme.accent,
                            theme.accent_soft,
                            theme.accent_border,
                            true,
                        );
                        paint_badge(
                            ui,
                            &total_dur,
                            theme.text_dim,
                            theme.glass_recessed,
                            theme.border,
                            true,
                        );
                    });

                    ui.add_space(8.0);

                    let row_h = if app.config.compact_density { 50.0 } else { 58.0 };
                    // Move the list out for the draw, so no track is cloned
                    // on each frame.
                    let queue_snapshot = std::mem::take(&mut app.queue);
                    let eq_phase = app.motion.eq_phase;
                    let is_playing = app.status == PlaybackStatus::Playing;
                    let active_idx = app.queue_index;

                    egui::ScrollArea::vertical()
                        .id_salt("queue_scroll")
                        .auto_shrink([false, false])
                        .show(ui, |ui| {
                            for (i, track) in queue_snapshot.iter().enumerate() {
                                let is_current = i == active_idx;
                                let row_w = ui.available_width();
                                let (rect, resp) = ui.allocate_exact_size(
                                    Vec2::new(row_w, row_h),
                                    egui::Sense::click(),
                                );

                                if resp.clicked() {
                                    app.send_cmd(DaemonCommand::PlayIndex { index: i });
                                }

                                let bg = if is_current {
                                    theme.accent_soft
                                } else if resp.hovered() {
                                    theme.glass_elevated
                                } else {
                                    with_alpha(theme.glass_recessed, 145)
                                };
                                let border = if is_current {
                                    theme.accent_border
                                } else if resp.hovered() {
                                    theme.border_strong
                                } else {
                                    with_alpha(theme.border, 18)
                                };

                                ui.painter().rect_filled(rect, Rounding::same(11.0), bg);
                                ui.painter().rect_stroke(
                                    rect,
                                    Rounding::same(11.0),
                                    Stroke::new(1.0_f32, border),
                                );

                                ui.allocate_new_ui(
                                    egui::UiBuilder::new()
                                        .max_rect(rect.shrink2(Vec2::new(8.0, 6.0))),
                                    |ui| {
                                        ui.horizontal_centered(|ui| {
                                            let (idx_rect, _) = ui.allocate_exact_size(
                                                Vec2::new(22.0, 20.0),
                                                egui::Sense::hover(),
                                            );
                                            if is_current {
                                                paint_equalizer_bars(
                                                    ui.painter(),
                                                    idx_rect.shrink2(Vec2::new(2.0, 3.0)),
                                                    eq_phase,
                                                    is_playing,
                                                    theme.accent,
                                                );
                                            } else {
                                                ui.painter().text(
                                                    idx_rect.center(),
                                                    egui::Align2::CENTER_CENTER,
                                                    format!("{:02}", i + 1),
                                                    egui::FontId::monospace(10.5),
                                                    theme.text_faint,
                                                );
                                            }

                                            let thumb_sz = row_h - 16.0;
                                            let (art_rect, _) = ui.allocate_exact_size(
                                                Vec2::splat(thumb_sz),
                                                egui::Sense::hover(),
                                            );
                                            app.media.paint_track_artwork(
                                                ui,
                                                art_rect,
                                                7.0,
                                                Some(track),
                                                theme,
                                                false,
                                            );

                                            ui.add_space(4.0);

                                            let dur_w = 42.0;
                                            let text_w = (ui.available_width() - dur_w - 8.0).max(60.0);
                                            ui.allocate_ui_with_layout(
                                                Vec2::new(text_w, row_h - 12.0),
                                                egui::Layout::top_down(egui::Align::LEFT),
                                                |ui| {
                                                    ui.add_space(2.0);
                                                    ui.add(
                                                        egui::Label::new(
                                                            RichText::new(track.display_title())
                                                                .size(12.5)
                                                                .strong()
                                                                .color(if is_current {
                                                                    theme.accent
                                                                } else {
                                                                    theme.text
                                                                }),
                                                        )
                                                        .truncate(),
                                                    );
                                                    ui.add(
                                                        egui::Label::new(
                                                            RichText::new(track.display_artists())
                                                                .size(11.0)
                                                                .color(theme.text_dim),
                                                        )
                                                        .truncate(),
                                                    );
                                                },
                                            );

                                            ui.with_layout(
                                                egui::Layout::right_to_left(egui::Align::Center),
                                                |ui| {
                                                    ui.label(
                                                        RichText::new(track.duration_str())
                                                            .size(10.5)
                                                            .monospace()
                                                            .color(theme.text_faint),
                                                    );
                                                },
                                            );
                                        });
                                    },
                                );
                                ui.add_space(4.0);
                            }
                        });
                    app.queue = queue_snapshot;
                },
            );
        });
}
