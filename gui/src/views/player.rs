//! Full player view. It opens when a song plays and replaces the home page,
//! like a separate page. Cover and controls on the left, lyrics on the right.

use eframe::egui::{self, Pos2, Rect, RichText, Rounding, Sense, Stroke, Vec2};

use crate::app::LiteMusicApp;
use crate::daemon::DaemonCommand;
use crate::glass::{
    glass_frame, glass_icon_button, paint_badge, paint_equalizer_bars, GlassLevel,
    IconKind,
};
use crate::model::{PlaybackStatus, ToastKind};
use crate::theme::{with_alpha, ThemeTokens};

pub fn render(app: &mut LiteMusicApp, ui: &mut egui::Ui, theme: &ThemeTokens) {
    let Some(track) = app.current_track.clone() else {
        return;
    };
    let stage = ui.available_rect_before_wrap();

    // Top row: back to home and the live status.
    let top_rect = Rect::from_min_max(stage.min, Pos2::new(stage.right(), stage.top() + 34.0));
    ui.allocate_new_ui(egui::UiBuilder::new().max_rect(top_rect), |ui| {
        ui.horizontal(|ui| {
            let back = ui.add(
                egui::Button::new(
                    RichText::new("‹  Home")
                        .size(12.5)
                        .strong()
                        .color(theme.text),
                )
                .fill(with_alpha(theme.glass_base, 160))
                .stroke(Stroke::new(1.0_f32, theme.border_strong))
                .rounding(Rounding::same(14.0)),
            );
            if back.on_hover_text("Back to home (Esc)").clicked() {
                app.show_home = true;
            }
            ui.add_space(8.0);
            let (dot_col, label) = match app.status {
                PlaybackStatus::Playing => (theme.success, "PLAYING NOW"),
                PlaybackStatus::Paused => (theme.warning, "PAUSED"),
                PlaybackStatus::Loading => (theme.accent, "RESOLVING AUDIO"),
                PlaybackStatus::Error => (theme.danger, "PLAYBACK ERROR"),
                _ => (theme.text_faint, "PLAYER"),
            };
            let (dr, _) = ui.allocate_exact_size(Vec2::new(10.0, 14.0), Sense::hover());
            ui.painter().circle_filled(dr.center(), 3.5, dot_col);
            ui.label(
                RichText::new(label)
                    .size(10.5)
                    .strong()
                    .extra_letter_spacing(1.4)
                    .color(theme.text_faint),
            );
            if app.status == PlaybackStatus::Error && !app.playback_error.is_empty() {
                ui.add_space(8.0);
                ui.add(
                    egui::Label::new(
                        RichText::new(&app.playback_error)
                            .size(11.5)
                            .color(theme.danger),
                    )
                    .truncate(),
                );
            }
        });
    });

    ui.add_space(8.0);
    // Leave room at the bottom for the search capsule.
    let mut content = ui.available_rect_before_wrap();
    content.max.y = content.bottom() - 62.0;
    if content.height() < 160.0 {
        return;
    }
    let gap = 14.0;
    let lyrics_w = (content.width() * 0.42)
        .clamp(280.0, 560.0)
        .min((content.width() - 260.0).max(200.0));
    let left_w = (content.width() - lyrics_w - gap).max(240.0);
    let left_rect = Rect::from_min_max(content.min, Pos2::new(content.left() + left_w, content.bottom()));
    let right_rect = Rect::from_min_max(Pos2::new(left_rect.right() + gap, content.top()), content.max);

    // Left page: large cover, name, actions.
    ui.allocate_new_ui(egui::UiBuilder::new().max_rect(left_rect), |ui| {
        glass_frame(
            ui,
            24.0,
            Vec2::new(22.0, 18.0),
            GlassLevel::Base,
            theme,
            app.status == PlaybackStatus::Playing,
            |ui| {
                let inner_w = (left_w - 44.0).max(160.0);
                ui.set_min_width(inner_w);
                let art_size = (inner_w - 24.0)
                    .min(content.height() - 278.0)
                    .clamp(110.0, 330.0);

                let art_tint = app
                    .media
                    .get_artwork(&track.video_id)
                    .and_then(|a| a.accent_color);

                ui.vertical_centered(|ui| {
                    let (art_rect, _) = ui.allocate_exact_size(Vec2::splat(art_size), Sense::hover());
                    if let Some(tint) = art_tint {
                        ui.painter().circle_filled(
                            art_rect.center() + Vec2::new(0.0, 10.0),
                            art_size * 0.58,
                            with_alpha(tint, if theme.dark { 40 } else { 26 }),
                        );
                    }
                    app.media
                        .paint_track_artwork(ui, art_rect, 20.0, Some(&track), theme, true);

                    ui.add_space(16.0);
                    ui.add(
                        egui::Label::new(
                            RichText::new(track.display_title())
                                .size(25.0)
                                .strong()
                                .color(theme.text),
                        )
                        .truncate(),
                    );
                    ui.add_space(3.0);
                    ui.add(
                        egui::Label::new(
                            RichText::new(track.display_artists())
                                .size(14.5)
                                .color(theme.text_dim),
                        )
                        .truncate(),
                    );

                    ui.add_space(10.0);
                    ui.horizontal(|ui| {
                        ui.with_layout(egui::Layout::centered_and_justified(egui::Direction::LeftToRight), |ui| {
                            ui.horizontal(|ui| {
                                ui.spacing_mut().item_spacing = Vec2::new(8.0, 6.0);
                                if let Some(album) = track.display_album() {
                                    paint_badge(
                                        ui,
                                        album,
                                        theme.text_dim,
                                        with_alpha(theme.glass_recessed, 130),
                                        theme.border,
                                        false,
                                    );
                                }
                                paint_badge(
                                    ui,
                                    &track.duration_str(),
                                    theme.text_faint,
                                    with_alpha(theme.glass_recessed, 110),
                                    theme.border,
                                    true,
                                );
                                for tag in app.dsp.active_tags() {
                                    paint_badge(
                                        ui,
                                        &tag,
                                        theme.accent,
                                        theme.accent_soft,
                                        with_alpha(theme.accent_border, 90),
                                        true,
                                    );
                                }
                            });
                        });
                    });

                    ui.add_space(16.0);

                    // Transport row
                    ui.horizontal(|ui| {
                        let row_w = 34.0 + 8.0 + 46.0 + 8.0 + 34.0 + 10.0 + 34.0;
                        ui.add_space(((inner_w - row_w) * 0.5).max(0.0));
                        if glass_icon_button(ui, Vec2::splat(34.0), IconKind::Prev, theme, false, false, "Previous Track").clicked() {
                            app.send_cmd(DaemonCommand::Prev);
                        }
                        if app.status == PlaybackStatus::Loading {
                            let (spin_rect, _) = ui.allocate_exact_size(Vec2::splat(46.0), Sense::hover());
                            ui.painter().circle_filled(spin_rect.center(), 23.0, theme.accent_soft);
                            ui.painter().circle_stroke(spin_rect.center(), 23.0, Stroke::new(1.0_f32, theme.accent_border));
                            ui.allocate_new_ui(egui::UiBuilder::new().max_rect(spin_rect.shrink(12.0)), |ui| {
                                ui.spinner();
                            });
                        } else {
                            let icon = if app.status == PlaybackStatus::Playing { IconKind::Pause } else { IconKind::Play };
                            if glass_icon_button(ui, Vec2::splat(46.0), icon, theme, app.status == PlaybackStatus::Playing, true, "Play / Pause (Space)").clicked() {
                                app.send_cmd(DaemonCommand::Toggle);
                            }
                        }
                        if glass_icon_button(ui, Vec2::splat(34.0), IconKind::Next, theme, false, false, "Next Track").clicked() {
                            app.send_cmd(DaemonCommand::Next);
                        }
                        ui.add_space(6.0);
                        if glass_icon_button(ui, Vec2::splat(34.0), IconKind::Stop, theme, false, false, "Stop Playback").clicked() {
                            app.send_cmd(DaemonCommand::Stop);
                        }
                    });

                    ui.add_space(12.0);

                    // Action chips
                    ui.horizontal(|ui| {
                        let chips_w = 80.0 + 8.0 + 84.0 + 8.0 + 92.0 + 8.0 + 44.0;
                        ui.add_space(((inner_w - chips_w) * 0.5).max(0.0));
                        ui.spacing_mut().item_spacing.x = 8.0;
                        let chip = |ui: &mut egui::Ui, label: &str| {
                            ui.add(
                                egui::Button::new(RichText::new(label).size(12.0).color(theme.text_dim))
                                    .min_size(Vec2::new(76.0, 30.0))
                                    .fill(with_alpha(theme.glass_recessed, 120))
                                    .stroke(Stroke::new(1.0_f32, theme.border))
                                    .rounding(Rounding::same(15.0)),
                            )
                        };
                        if chip(ui, "Restart").clicked() {
                            app.send_cmd(DaemonCommand::Seek { position_ms: 0 });
                        }
                        if chip(ui, "Audio FX").clicked() {
                            app.dsp_open = !app.dsp_open;
                        }
                        if chip(ui, "Download").clicked() {
                            app.send_cmd(DaemonCommand::Download { video_id: track.video_id.clone() });
                            app.toast(ToastKind::Info, "Download started. Playback keeps streaming.");
                        }
                        let (mr, _) = ui.allocate_exact_size(Vec2::new(40.0, 24.0), Sense::hover());
                        paint_equalizer_bars(ui.painter(), mr, app.motion.eq_phase, app.status == PlaybackStatus::Playing, theme.accent);
                    });
                });
            },
        );
    });

    // Right page: lyrics, inline in the window. It follows the song.
    ui.allocate_new_ui(egui::UiBuilder::new().max_rect(right_rect), |ui| {
        crate::views::overlays::lyrics_inline(app, ui, theme);
    });
}
