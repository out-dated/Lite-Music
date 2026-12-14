//! Main center stage: Now Playing Studio hero, full-width recent/explore grid,
//! lower-mid floating search capsule with smooth slide-up motion into live search results.

use eframe::egui::{self, Color32, Pos2, Rect, RichText, Rounding, Sense, Stroke, Vec2};

use crate::app::LiteMusicApp;
use crate::daemon::DaemonCommand;
use crate::glass::{
    glass_frame, glass_icon_button, paint_badge, paint_equalizer_bars, paint_glass_panel,
    paint_icon, GlassLevel, IconKind,
};
use crate::model::{PlaybackStatus, SearchFilter, SearchState, ToastKind, Track};
use crate::motion::ease_out_cubic;
use crate::theme::{lerp_color, with_alpha, ThemeTokens};

const DISCOVERY_PROMPTS: [&str; 8] = [
    "Phonk",
    "Funk",
    "Drift Phonk",
    "Brazilian Funk",
    "Daft Punk",
    "Nujabes",
    "Khruangbin",
    "Tame Impala",
];

pub fn render(app: &mut LiteMusicApp, ctx: &egui::Context, theme: &ThemeTokens) {
    let right_pad = if app.config.queue_open { 6.0 } else { 16.0 };
    egui::CentralPanel::default()
        .frame(egui::Frame::none().inner_margin(egui::Margin {
            left: 16.0,
            right: right_pad,
            top: 2.0,
            bottom: 2.0,
        }))
        .show(ctx, |ui| {
            let stage_rect = ui.available_rect_before_wrap();
            let t = ease_out_cubic(app.motion.search_progress);

            // 1. Resting / Browsing Studio Stage (Hero + Recent/Explore)
            if t < 0.96 {
                render_browsing_stage(app, ui, stage_rect, theme, 1.0 - t);
            }

            // 2. Frosted Backdrop Scrim when search workspace is active
            if t > 0.01 {
                let scrim_alpha = if theme.dark {
                    (t * 190.0) as u8
                } else {
                    (t * 205.0) as u8
                };
                ui.painter().rect_filled(
                    stage_rect,
                    Rounding::same(18.0),
                    with_alpha(theme.bg_top, scrim_alpha),
                );
            }

            // 3. Interpolated Search Capsule (Lower-Mid <-> Top-Header)
            let search_rect = compute_search_rect(stage_rect, t);
            render_sliding_search_bar(app, ui, search_rect, theme, t);

            // 4. Expanded Search Results & Live Suggestions Workspace (ONLY when active)
            if t > 0.18 {
                let content_alpha = ((t - 0.18) / 0.82).clamp(0.0, 1.0);
                let workspace_rect = Rect::from_min_max(
                    Pos2::new(search_rect.left(), search_rect.bottom() + 10.0),
                    Pos2::new(search_rect.right(), stage_rect.bottom()),
                );
                if workspace_rect.height() > 60.0 {
                    render_search_workspace(app, ui, workspace_rect, theme, content_alpha);
                }
            }
        });
}

fn compute_search_rect(stage: Rect, t: f32) -> Rect {
    let idle_w = (stage.width() * 0.66)
        .clamp(380.0, 620.0)
        .min(stage.width());
    let active_w = stage.width();
    let width = idle_w + (active_w - idle_w) * t;

    let idle_h = 52.0;
    let active_h = 48.0;
    let height = idle_h + (active_h - idle_h) * t;

    // Lower-middle resting position well clear of Hero + Recent grid above
    let min_idle_y = stage.top() + (stage.height() * 0.62).min(385.0);
    let max_idle_y = (stage.bottom() - height - 22.0).max(stage.top() + 140.0);
    let idle_top = (stage.top() + stage.height() * 0.72 - height * 0.5)
        .clamp(min_idle_y.min(max_idle_y), max_idle_y);
    let active_top = stage.top();

    let top = idle_top + (active_top - idle_top) * t;
    let left = stage.center().x - width * 0.5;
    Rect::from_min_size(Pos2::new(left, top), Vec2::new(width, height))
}

fn render_browsing_stage(
    app: &mut LiteMusicApp,
    ui: &mut egui::Ui,
    stage_rect: Rect,
    theme: &ThemeTokens,
    visibility: f32,
) {
    let interactive = visibility > 0.85;
    ui.allocate_new_ui(egui::UiBuilder::new().max_rect(stage_rect), |ui| {
        ui.add_enabled_ui(interactive, |ui| {
            ui.vertical(|ui| {
                render_hero_card(app, ui, theme);
                ui.add_space(12.0);
                if app.config.feed_enabled
                    && (!app.feed.is_empty() || app.feed_state == SearchState::Loading)
                {
                    render_feed_strip(app, ui, theme);
                    ui.add_space(10.0);
                }
                if !app.recent_tracks.is_empty() {
                    render_recent_strip(app, ui, theme);
                } else if app.feed.is_empty() {
                    render_discovery_strip(app, ui, theme);
                }
                if !app.local_tracks.is_empty() {
                    ui.add_space(10.0);
                    render_local_strip(app, ui, theme);
                }
            });
        });
    });
}

fn render_hero_card(app: &mut LiteMusicApp, ui: &mut egui::Ui, theme: &ThemeTokens) {
    let track_opt = app.current_track.clone();
    let art_tint = track_opt
        .as_ref()
        .and_then(|t| app.media.get_artwork(&t.video_id))
        .and_then(|a| a.accent_color);

    glass_frame(
        ui,
        26.0,
        Vec2::new(22.0, 20.0),
        GlassLevel::Base,
        theme,
        app.status == PlaybackStatus::Playing,
        |ui| {
            let avail_w = ui.available_width();
            ui.set_min_width(avail_w);
            let art_size = (avail_w * 0.24).clamp(168.0, 214.0);

            ui.horizontal(|ui| {
                // -------- Album artwork card --------
                let (art_rect, _) =
                    ui.allocate_exact_size(Vec2::splat(art_size), egui::Sense::hover());
                if let Some(tint) = art_tint {
                    ui.painter().circle_filled(
                        art_rect.center() + Vec2::new(0.0, 6.0),
                        art_size * 0.62,
                        with_alpha(tint, if theme.dark { 34 } else { 22 }),
                    );
                }
                app.media.paint_track_artwork(
                    ui,
                    art_rect,
                    16.0,
                    track_opt.as_ref(),
                    theme,
                    true,
                );

                ui.add_space(24.0);

                // -------- Track details --------
                ui.vertical(|ui| {
                    ui.set_min_width((avail_w - art_size - 30.0).max(220.0));
                    let status_color = match app.status {
                        PlaybackStatus::Playing => theme.success,
                        PlaybackStatus::Paused => theme.warning,
                        PlaybackStatus::Loading => theme.accent,
                        PlaybackStatus::Error => theme.danger,
                        _ => theme.text_faint,
                    };

                    ui.horizontal(|ui| {
                        let dot = status_color;
                        let (dr, _) =
                            ui.allocate_exact_size(Vec2::new(8.0, 12.0), egui::Sense::hover());
                        ui.painter().circle_filled(dr.center(), 3.0, dot);
                        ui.label(
                            RichText::new(if track_opt.is_some() {
                                "NOW PLAYING"
                            } else {
                                "READY TO PLAY"
                            })
                            .size(10.5)
                            .strong()
                            .extra_letter_spacing(1.4)
                            .color(theme.text_faint),
                        );
                        if track_opt.is_some() {
                            ui.add_space(6.0);
                            ui.label(
                                RichText::new(format!(
                                    "{:02} / {:02}",
                                    app.queue_index + 1,
                                    app.queue.len().max(1)
                                ))
                                .size(10.5)
                                .monospace()
                                .color(theme.text_faint),
                            );
                        }
                    });

                    ui.add_space(10.0);

                    if let Some(track) = track_opt {
                        ui.add(
                            egui::Label::new(
                                RichText::new(track.display_title())
                                    .size(29.0)
                                    .strong()
                                    .color(theme.text),
                            )
                            .truncate(),
                        );
                        ui.add_space(4.0);
                        ui.add(
                            egui::Label::new(
                                RichText::new(track.display_artists())
                                    .size(15.0)
                                    .color(theme.text_dim),
                            )
                            .truncate(),
                        );

                        ui.add_space(12.0);

                        ui.horizontal_wrapped(|ui| {
                            ui.spacing_mut().item_spacing = Vec2::new(8.0, 6.0);
                            if let Some(album) = track.display_album() {
                                paint_badge(
                                    ui,
                                    album,
                                    theme.text_dim,
                                    with_alpha(theme.glass_recessed, 120),
                                    theme.border,
                                    false,
                                );
                            }
                            paint_badge(
                                ui,
                                &track.duration_str(),
                                theme.text_faint,
                                with_alpha(theme.glass_recessed, 100),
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

                        ui.add_space(16.0);

                        ui.horizontal(|ui| {
                            let is_playing = app.status == PlaybackStatus::Playing;
                            let main_label = if app.status == PlaybackStatus::Loading {
                                "Resolving"
                            } else if is_playing {
                                "Pause"
                            } else {
                                "Play"
                            };
                            let main_btn = ui.add(
                                egui::Button::new(
                                    RichText::new(main_label).size(13.5).strong().color(
                                        if theme.dark {
                                            Color32::from_rgb(8, 12, 20)
                                        } else {
                                            Color32::WHITE
                                        },
                                    ),
                                )
                                .min_size(Vec2::new(90.0, 34.0))
                                .fill(if app.status == PlaybackStatus::Loading {
                                    theme.accent_soft
                                } else {
                                    theme.accent
                                })
                                .rounding(Rounding::same(17.0)),
                            );
                            if main_btn.clicked() {
                                app.send_cmd(DaemonCommand::Toggle);
                            }

                            let ghost = |ui: &mut egui::Ui, label: &str| {
                                ui.add(
                                    egui::Button::new(
                                        RichText::new(label).size(12.5).color(theme.text_dim),
                                    )
                                    .min_size(Vec2::new(74.0, 32.0))
                                    .fill(with_alpha(theme.glass_recessed, 90))
                                    .stroke(Stroke::new(1.0_f32, theme.border))
                                    .rounding(Rounding::same(16.0)),
                                )
                            };
                            if ghost(ui, "Restart").clicked() {
                                app.send_cmd(DaemonCommand::Seek { position_ms: 0 });
                            }
                            if ghost(ui, "Audio FX").clicked() {
                                app.dsp_open = !app.dsp_open;
                            }
                            if ghost(ui, "Download").clicked() {
                                app.send_cmd(DaemonCommand::Download {
                                    video_id: track.video_id.clone(),
                                });
                                app.toast(
                                    ToastKind::Info,
                                    "Download started. Playback keeps streaming.",
                                );
                            }

                            ui.with_layout(
                                egui::Layout::right_to_left(egui::Align::Center),
                                |ui| {
                                    // Level meter: a small restrained signal bars motif.
                                    let (mr, _) = ui.allocate_exact_size(
                                        Vec2::new(46.0, 26.0),
                                        egui::Sense::hover(),
                                    );
                                    paint_equalizer_bars(
                                        ui.painter(),
                                        mr,
                                        app.motion.eq_phase,
                                        app.status == PlaybackStatus::Playing,
                                        theme.accent,
                                    );
                                },
                            );
                        });
                    } else {
                        ui.label(
                            RichText::new("Pick a track, then press play.")
                                .size(26.0)
                                .strong()
                                .color(theme.text),
                        );
                        ui.add_space(6.0);
                        ui.label(
                            RichText::new(
                                "Search from the bar below. Results appear as you type.",
                            )
                            .size(13.0)
                            .color(theme.text_dim),
                        );
                        ui.add_space(16.0);
                        ui.horizontal_wrapped(|ui| {
                            for prompt in DISCOVERY_PROMPTS.iter().take(4) {
                                let chip = ui.add(
                                    egui::Button::new(
                                        RichText::new(*prompt).size(12.0).color(theme.text),
                                    )
                                    .fill(with_alpha(theme.glass_recessed, 90))
                                    .stroke(Stroke::new(1.0_f32, theme.border))
                                    .rounding(Rounding::same(15.0)),
                                );
                                if chip.clicked() {
                                    app.search_query = (*prompt).to_string();
                                    app.send_search();
                                }
                            }
                        });
                    }
                });
            });
        },
    );
}

fn render_discovery_strip(app: &mut LiteMusicApp, ui: &mut egui::Ui, theme: &ThemeTokens) {
    glass_frame(
        ui,
        16.0,
        Vec2::new(18.0, 14.0),
        GlassLevel::Base,
        theme,
        false,
        |ui| {
            let avail_w = ui.available_width();
            ui.set_min_width(avail_w);
            ui.horizontal(|ui| {
                ui.label(
                    RichText::new("QUICK EXPLORE")
                        .size(11.0)
                        .strong()
                        .color(theme.text_faint),
                );
                ui.add_space(6.0);
                ui.label(
                    RichText::new("Jump straight into a search or press / below")
                        .size(12.0)
                        .color(theme.text_dim),
                );
            });
            ui.add_space(8.0);
            let cols = DISCOVERY_PROMPTS.len().min(6) as f32;
            let gap = 8.0;
            let btn_w = ((avail_w - gap * (cols - 1.0)) / cols).max(90.0);
            ui.horizontal(|ui| {
                for prompt in DISCOVERY_PROMPTS.iter().take(6) {
                    let chip = ui.add_sized(
                        [btn_w, 34.0],
                        egui::Button::new(RichText::new(*prompt).size(12.5).color(theme.text))
                            .fill(theme.glass_elevated)
                            .stroke(Stroke::new(1.0_f32, theme.border_strong))
                            .rounding(Rounding::same(10.0)),
                    );
                    if chip.clicked() {
                        app.search_query = prompt.to_string();
                        app.send_search();
                    }
                }
            });
        },
    );
}

fn render_recent_strip(app: &mut LiteMusicApp, ui: &mut egui::Ui, theme: &ThemeTokens) {
    glass_frame(
        ui,
        16.0,
        Vec2::new(16.0, 12.0),
        GlassLevel::Base,
        theme,
        false,
        |ui| {
            let avail_w = ui.available_width();
            ui.set_min_width(avail_w);
            ui.horizontal(|ui| {
                ui.label(
                    RichText::new("RECENTLY PLAYED")
                        .size(11.0)
                        .strong()
                        .color(theme.text_faint),
                );
                ui.with_layout(egui::Layout::right_to_left(egui::Align::Center), |ui| {
                    ui.label(
                        RichText::new(format!("{} in session", app.recent_tracks.len()))
                            .size(11.0)
                            .monospace()
                            .color(theme.text_faint),
                    );
                });
            });
            ui.add_space(8.0);
            let recents: Vec<Track> = app.recent_tracks.iter().take(3).cloned().collect();
            let cols = recents.len().max(1) as f32;
            let gap = 10.0;
            // One row rect, then fixed card rects: cards can never overlap.
            let card_w = ((avail_w - gap * (cols - 1.0)) / cols).max(80.0);
            let (row_rect, _) = ui.allocate_exact_size(Vec2::new(avail_w, 58.0), Sense::hover());

            for (i, track) in recents.iter().enumerate() {
                let rect = Rect::from_min_size(
                    Pos2::new(row_rect.left() + i as f32 * (card_w + gap), row_rect.top()),
                    Vec2::new(card_w, row_rect.height()),
                );
                let resp = ui.interact(rect, egui::Id::new(("recent_card", i)), Sense::click());
                let is_current = app
                    .current_track
                    .as_ref()
                    .map(|c| c.video_id == track.video_id)
                    .unwrap_or(false);
                if resp.clicked() {
                    app.play_track(ui.ctx(), track.clone());
                }
                let bg = if is_current {
                    theme.accent_soft
                } else if resp.hovered() {
                    theme.glass_elevated
                } else {
                    with_alpha(theme.glass_recessed, 170)
                };
                let border = if is_current {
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
                        {
                            let (ar, _) =
                                ui.allocate_exact_size(Vec2::splat(40.0), Sense::hover());
                            app.media.paint_track_artwork(
                                ui,
                                ar,
                                8.0,
                                Some(track),
                                theme,
                                false,
                            );
                            ui.add_space(4.0);
                            ui.vertical(|ui| {
                                ui.set_max_width((card_w - 70.0).max(40.0));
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
                                        RichText::new(format!(
                                            "{} · {}",
                                            track.display_artists(),
                                            track.duration_str()
                                        ))
                                        .size(11.0)
                                        .color(theme.text_dim),
                                    )
                                    .truncate(),
                                );
                            });
                        }
                    },
                );
            }
        },
    );
}

/// Cards in one even row. Every card gets the same width, so nothing overlaps.
fn render_card_row(
    app: &mut LiteMusicApp,
    ui: &mut egui::Ui,
    theme: &ThemeTokens,
    id_prefix: &'static str,
    tracks: &[Track],
) {
    let avail_w = ui.available_width();
    let gap = 10.0;
    let cols = tracks.len().max(1) as f32;
    let card_w = ((avail_w - gap * (cols - 1.0)) / cols).max(80.0);
    let (row_rect, _) = ui.allocate_exact_size(Vec2::new(avail_w, 58.0), Sense::hover());

    for (i, track) in tracks.iter().enumerate() {
        let rect = Rect::from_min_size(
            Pos2::new(row_rect.left() + i as f32 * (card_w + gap), row_rect.top()),
            Vec2::new(card_w, row_rect.height()),
        );
        let resp = ui.interact(rect, egui::Id::new((id_prefix, i)), Sense::click());
        let is_current = app
            .current_track
            .as_ref()
            .map(|c| c.video_id == track.video_id)
            .unwrap_or(false);
        if resp.clicked() {
            app.play_track(ui.ctx(), track.clone());
        }
        let bg = if is_current {
            theme.accent_soft
        } else if resp.hovered() {
            theme.glass_elevated
        } else {
            with_alpha(theme.glass_recessed, 170)
        };
        let border = if is_current {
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
                let (ar, _) = ui.allocate_exact_size(Vec2::splat(40.0), Sense::hover());
                app.media.paint_track_artwork(ui, ar, 8.0, Some(track), theme, false);
                ui.add_space(4.0);
                ui.vertical(|ui| {
                    ui.set_max_width((card_w - 70.0).max(40.0));
                    ui.add(
                        egui::Label::new(
                            RichText::new(track.display_title())
                                .size(12.5)
                                .strong()
                                .color(if is_current { theme.accent } else { theme.text }),
                        )
                        .truncate(),
                    );
                    ui.add(
                        egui::Label::new(
                            RichText::new(format!(
                                "{} · {}",
                                track.display_artists(),
                                if track.duration_ms > 0 {
                                    track.duration_str()
                                } else {
                                    "local".to_string()
                                }
                            ))
                            .size(11.0)
                            .color(theme.text_dim),
                        )
                        .truncate(),
                    );
                });
            },
        );
    }
}

fn render_feed_strip(app: &mut LiteMusicApp, ui: &mut egui::Ui, theme: &ThemeTokens) {
    glass_frame(
        ui,
        16.0,
        Vec2::new(16.0, 12.0),
        GlassLevel::Base,
        theme,
        false,
        |ui| {
            let avail_w = ui.available_width();
            ui.set_min_width(avail_w);
            ui.horizontal(|ui| {
                ui.label(
                    RichText::new("FOR YOU")
                        .size(11.0)
                        .strong()
                        .color(theme.accent),
                );
                ui.label(
                    RichText::new("from your listening")
                        .size(11.0)
                        .color(theme.text_faint),
                );
                ui.with_layout(egui::Layout::right_to_left(egui::Align::Center), |ui| {
                    if ui
                        .add(egui::Button::new(
                            RichText::new("Refresh")
                                .size(11.0)
                                .color(theme.text_dim),
                        )
                        .fill(theme.glass_recessed)
                        .stroke(Stroke::new(1.0_f32, theme.border))
                        .rounding(Rounding::same(8.0)))
                        .clicked()
                    {
                        app.feed_requested = false;
                        app.feed_seeds.clear();
                        app.request_feed();
                    }
                });
            });
            ui.add_space(8.0);
            if app.feed.is_empty() {
                ui.label(
                    RichText::new("Building your feed…")
                        .size(12.0)
                        .color(theme.text_dim),
                );
            } else {
                let tracks: Vec<Track> = app.feed.iter().take(3).cloned().collect();
                render_card_row(app, ui, theme, "feed_card", &tracks);
            }
        },
    );
}

fn render_local_strip(app: &mut LiteMusicApp, ui: &mut egui::Ui, theme: &ThemeTokens) {
    glass_frame(
        ui,
        16.0,
        Vec2::new(16.0, 12.0),
        GlassLevel::Base,
        theme,
        false,
        |ui| {
            let avail_w = ui.available_width();
            ui.set_min_width(avail_w);
            let folder = app
                .config
                .music_folder
                .as_deref()
                .and_then(|p| p.rsplit('/').next())
                .unwrap_or("Music folder")
                .to_string();
            ui.horizontal(|ui| {
                ui.label(
                    RichText::new("MY FOLDER")
                        .size(11.0)
                        .strong()
                        .color(theme.text_faint),
                );
                ui.label(RichText::new(folder).size(11.0).color(theme.text_dim));
                ui.with_layout(egui::Layout::right_to_left(egui::Align::Center), |ui| {
                    ui.label(
                        RichText::new(format!("{} files", app.local_tracks.len()))
                            .size(11.0)
                            .monospace()
                            .color(theme.text_faint),
                    );
                });
            });
            ui.add_space(8.0);
            let tracks: Vec<Track> = app.local_tracks.iter().take(3).cloned().collect();
            render_card_row(app, ui, theme, "local_card", &tracks);
        },
    );
}

fn render_sliding_search_bar(
    app: &mut LiteMusicApp,
    ui: &mut egui::Ui,
    search_rect: Rect,
    theme: &ThemeTokens,
    t: f32,
) {
    let rounding = 26.0 - 11.0 * t;
    let active = app.motion.is_search_active();
    paint_glass_panel(
        ui.painter(),
        search_rect,
        rounding,
        GlassLevel::Elevated,
        theme,
        active,
    );

    if t < 0.25 {
        let glow_alpha = ((1.0 - t / 0.25) * 40.0) as u8;
        ui.painter().rect_stroke(
            search_rect.expand(1.0),
            Rounding::same(rounding + 1.0),
            Stroke::new(1.0_f32, with_alpha(theme.accent, glow_alpha)),
        );
    }

    if !active {
        let capsule_resp = ui.interact(
            search_rect,
            egui::Id::new("search_capsule_bg"),
            Sense::click(),
        );
        if capsule_resp.clicked() {
            app.motion.activate_search(true);
        }
    }

    let inner = search_rect.shrink2(Vec2::new(16.0, 6.0));
    ui.allocate_new_ui(egui::UiBuilder::new().max_rect(inner), |ui| {
        ui.horizontal_centered(|ui| {
            let (icon_rect, icon_resp) =
                ui.allocate_exact_size(Vec2::splat(26.0), Sense::click());
            paint_icon(
                ui.painter(),
                icon_rect.center(),
                17.0,
                IconKind::Search,
                if active {
                    theme.accent
                } else {
                    theme.text_dim
                },
            );
            if icon_resp.clicked() {
                if active && !app.search_query.trim().is_empty() {
                    app.send_search();
                } else {
                    app.motion.activate_search(true);
                }
            }

            ui.add_space(6.0);

            let has_query = !app.search_query.is_empty();
            let right_reserve = if active {
                if has_query {
                    158.0
                } else {
                    84.0
                }
            } else if has_query {
                122.0
            } else {
                80.0
            };

            let input_w = (ui.available_width() - right_reserve).max(120.0);
            let text_edit = egui::TextEdit::singleline(&mut app.search_query)
                .id(egui::Id::new("studio_search_input"))
                .hint_text("Search songs, artists, albums, moods…")
                .font(egui::FontId::proportional(15.0))
                .frame(false)
                .desired_width(input_w);

            // Keep the widget short so the text sits on the vertical centre
            // of the capsule, not near its top edge.
            let input_h = 26.0;
            let response = ui.add_sized([input_w, input_h], text_edit);

            if app.motion.focus_search_input {
                response.request_focus();
                app.motion.focus_search_input = false;
            }

            if response.gained_focus() || response.has_focus() {
                if !app.motion.is_search_active() {
                    app.motion.activate_search(false);
                }
            }

            if response.changed() {
                app.send_suggest();
            }

            if response.lost_focus() && ui.input(|i| i.key_pressed(egui::Key::Enter)) {
                app.send_search();
                response.request_focus();
            } else if response.has_focus() && ui.input(|i| i.key_pressed(egui::Key::Enter)) {
                app.send_search();
            }

            ui.with_layout(egui::Layout::right_to_left(egui::Align::Center), |ui| {
                if active {
                    let collapse_btn = ui.add(
                        egui::Button::new(
                            RichText::new("Esc")
                                .size(11.5)
                                .monospace()
                                .color(theme.text),
                        )
                        .fill(theme.glass_recessed)
                        .stroke(Stroke::new(1.0_f32, theme.border_strong))
                        .rounding(Rounding::same(8.0)),
                    );
                    if collapse_btn
                        .on_hover_text("Collapse search back to stage (Esc)")
                        .clicked()
                    {
                        app.motion.collapse_search();
                        ui.ctx().memory_mut(|m| {
                            if let Some(id) = m.focused() {
                                m.surrender_focus(id);
                            }
                        });
                    }
                } else {
                    paint_badge(
                        ui,
                        "/",
                        theme.text_dim,
                        theme.glass_recessed,
                        theme.border_strong,
                        true,
                    );
                }

                if has_query {
                    if glass_icon_button(
                        ui,
                        Vec2::splat(26.0),
                        IconKind::Close,
                        theme,
                        false,
                        false,
                        "Clear search text",
                    )
                    .clicked()
                    {
                        app.search_query.clear();
                        app.send_suggest();
                        if active {
                            app.motion.focus_search_input = true;
                        }
                    }

                    let go_btn = ui.add(
                        egui::Button::new(
                            RichText::new("Full Search").size(11.5).strong().color(
                                if theme.dark {
                                    Color32::from_rgb(10, 14, 24)
                                } else {
                                    Color32::WHITE
                                },
                            ),
                        )
                        .fill(theme.accent)
                        .rounding(Rounding::same(9.0)),
                    );
                    if go_btn.clicked() {
                        app.send_search();
                    }
                }
            });
        });
    });
}

fn render_search_workspace(
    app: &mut LiteMusicApp,
    ui: &mut egui::Ui,
    workspace_rect: Rect,
    theme: &ThemeTokens,
    alpha: f32,
) {
    let faded_theme = fade_theme(theme, alpha);
    paint_glass_panel(
        ui.painter(),
        workspace_rect,
        18.0,
        GlassLevel::Base,
        &faded_theme,
        false,
    );

    let inner_rect = workspace_rect.shrink2(Vec2::new(16.0, 14.0));
    ui.allocate_new_ui(egui::UiBuilder::new().max_rect(inner_rect), |ui| {
        // 1. Filter & Live Result Mode Telemetry Strip
        ui.horizontal_wrapped(|ui| {
            for filter in SearchFilter::ALL {
                let selected = app.search_filter == filter;
                let btn = ui.add(
                    egui::Button::new(
                        RichText::new(filter.label())
                            .size(11.5)
                            .color(if selected {
                                faded_theme.accent
                            } else {
                                faded_theme.text_dim
                            }),
                    )
                    .fill(if selected {
                        faded_theme.accent_soft
                    } else {
                        faded_theme.glass_recessed
                    })
                    .stroke(Stroke::new(
                        1.0_f32,
                        if selected {
                            faded_theme.accent_border
                        } else {
                            faded_theme.border
                        },
                    ))
                    .rounding(Rounding::same(9.0)),
                );
                if btn.clicked() {
                    app.search_filter = filter;
                    app.selected_index = 0;
                }
            }

            ui.with_layout(egui::Layout::right_to_left(egui::Align::Center), |ui| {
                if !app.search_results.is_empty() {
                    let filtered_len = app.filtered_results().len();
                    let mode_tag = if app.full_search_committed {
                        format!("CATALOG · {filtered_len} / {}", app.search_results.len())
                    } else {
                        format!("LIVE · {filtered_len} TRACKS")
                    };
                    paint_badge(
                        ui,
                        &mode_tag,
                        faded_theme.accent,
                        faded_theme.accent_soft,
                        faded_theme.accent_border,
                        true,
                    );
                }
                if !app.committed_query.is_empty() {
                    paint_badge(
                        ui,
                        &format!("“{}”", app.committed_query),
                        faded_theme.text_dim,
                        faded_theme.glass_recessed,
                        faded_theme.border,
                        false,
                    );
                }
            });
        });

        ui.add_space(8.0);

        // 2. Related Query Chips (live as you type)
        if let Some(suggestions) = app.suggestions.clone() {
            if !suggestions.queries.is_empty() {
                render_query_chips(app, ui, &suggestions, &faded_theme);
                ui.add_space(8.0);
            }
        }

        // 3. Structured Live Search Results
        egui::ScrollArea::vertical()
            .id_salt("search_results_scroll")
            .auto_shrink([false, false])
            .show(ui, |ui| match app.search_state {
                SearchState::Loading if app.search_results.is_empty() => {
                    ui.add_space(56.0);
                    ui.vertical_centered(|ui| {
                        ui.spinner();
                        ui.add_space(10.0);
                        ui.label(
                            RichText::new(format!(
                                "Searching InnerTube for “{}”…",
                                app.search_query.trim()
                            ))
                            .size(13.5)
                            .color(faded_theme.text_dim),
                        );
                    });
                }
                SearchState::Error => {
                    ui.add_space(36.0);
                    glass_frame(
                        ui,
                        14.0,
                        Vec2::new(18.0, 16.0),
                        GlassLevel::Recessed,
                        &faded_theme,
                        false,
                        |ui| {
                            ui.vertical_centered(|ui| {
                                ui.label(
                                    RichText::new("Search request failed")
                                        .size(15.0)
                                        .strong()
                                        .color(faded_theme.danger),
                                );
                                ui.add_space(4.0);
                                ui.label(
                                    RichText::new(&app.search_error)
                                        .size(12.5)
                                        .color(faded_theme.text_dim),
                                );
                                ui.add_space(10.0);
                                if ui.button("Retry Search").clicked() {
                                    app.send_search();
                                }
                            });
                        },
                    );
                }
                _ => {
                    let filtered = app.filtered_results();
                    if app.search_results.is_empty() {
                        render_empty_search_prompt(app, ui, &faded_theme);
                    } else if filtered.is_empty() {
                        ui.add_space(32.0);
                        ui.vertical_centered(|ui| {
                            ui.label(
                                RichText::new("No tracks match the active filter.")
                                    .size(14.0)
                                    .color(faded_theme.text_dim),
                            );
                            ui.add_space(8.0);
                            if ui.button("Show All Results").clicked() {
                                app.search_filter = SearchFilter::All;
                            }
                        });
                    } else {
                        for (orig_idx, track) in filtered {
                            render_track_result_card(app, ui, orig_idx, &track, &faded_theme);
                            ui.add_space(5.0);
                        }
                    }
                }
            });
    });
}

fn render_query_chips(
    app: &mut LiteMusicApp,
    ui: &mut egui::Ui,
    suggestions: &crate::model::SuggestData,
    theme: &ThemeTokens,
) {
    glass_frame(
        ui,
        12.0,
        Vec2::new(12.0, 8.0),
        GlassLevel::Recessed,
        theme,
        false,
        |ui| {
            ui.set_min_width(ui.available_width());
            ui.horizontal_wrapped(|ui| {
                ui.label(
                    RichText::new(format!("RELATED TO “{}”", suggestions.query))
                        .size(10.0)
                        .strong()
                        .color(theme.text_faint),
                );
                for q in suggestions.queries.iter().take(7) {
                    let pill = ui.add(
                        egui::Button::new(RichText::new(q).size(11.5).color(theme.text))
                            .fill(theme.glass_base)
                            .stroke(Stroke::new(1.0_f32, theme.border))
                            .rounding(Rounding::same(9.0)),
                    );
                    if pill.clicked() {
                        app.search_query = q.clone();
                        app.send_search();
                    }
                }
            });
        },
    );
}

fn render_empty_search_prompt(app: &mut LiteMusicApp, ui: &mut egui::Ui, theme: &ThemeTokens) {
    ui.add_space(24.0);
    glass_frame(
        ui,
        14.0,
        Vec2::new(18.0, 18.0),
        GlassLevel::Recessed,
        theme,
        false,
        |ui| {
            ui.set_min_width(ui.available_width());
            ui.vertical_centered(|ui| {
                let label = if app.search_state == SearchState::Ready
                    && !app.search_query.trim().is_empty()
                {
                    "No tracks found for this query"
                } else {
                    "Start typing — live results appear automatically"
                };
                ui.label(RichText::new(label).size(15.0).strong().color(theme.text));
                ui.add_space(4.0);
                ui.label(
                    RichText::new(
                        "Related queries and matching tracks stream in automatically as you type. Press Enter for full catalog results, or Esc to return.",
                    )
                    .size(12.0)
                    .color(theme.text_dim),
                );
                ui.add_space(12.0);
                ui.horizontal_wrapped(|ui| {
                    for prompt in DISCOVERY_PROMPTS {
                        if ui.button(prompt).clicked() {
                            app.search_query = prompt.to_string();
                            app.send_search();
                        }
                    }
                });
            });
        },
    );
}

fn render_track_result_card(
    app: &mut LiteMusicApp,
    ui: &mut egui::Ui,
    orig_idx: usize,
    track: &Track,
    theme: &ThemeTokens,
) {
    let is_current = app
        .current_track
        .as_ref()
        .map(|c| c.video_id == track.video_id)
        .unwrap_or(false);
    let is_playing = is_current && app.status == PlaybackStatus::Playing;
    let is_loading = is_current && app.status == PlaybackStatus::Loading;
    let is_selected = orig_idx == app.selected_index;
    let row_h = if app.config.compact_density { 56.0 } else { 64.0 };

    let row_w = ui.available_width();
    let (rect, row_resp) = ui.allocate_exact_size(Vec2::new(row_w, row_h), Sense::click());

    let bg = if is_current {
        theme.accent_soft
    } else if is_selected {
        lerp_color(theme.glass_elevated, theme.accent_soft, 0.40)
    } else if row_resp.hovered() {
        theme.glass_elevated
    } else {
        with_alpha(theme.glass_recessed, 165)
    };

    let border = if is_current || is_selected {
        theme.accent_border
    } else if row_resp.hovered() {
        theme.border_strong
    } else {
        theme.border
    };

    ui.painter().rect_filled(rect, Rounding::same(12.0), bg);
    ui.painter()
        .rect_stroke(rect, Rounding::same(12.0), Stroke::new(1.0_f32, border));

    let mut play_clicked = false;
    let mut download_clicked = false;

    ui.allocate_new_ui(
        egui::UiBuilder::new().max_rect(rect.shrink2(Vec2::new(10.0, 7.0))),
        |ui| {
            ui.horizontal_centered(|ui| {
                // 1. Index or live equalizer
                let (idx_rect, _) =
                    ui.allocate_exact_size(Vec2::new(28.0, 24.0), Sense::hover());
                if is_current {
                    paint_equalizer_bars(
                        ui.painter(),
                        idx_rect.shrink2(Vec2::new(4.0, 4.0)),
                        app.motion.eq_phase,
                        is_playing,
                        theme.accent,
                    );
                } else {
                    ui.painter().text(
                        idx_rect.center(),
                        egui::Align2::CENTER_CENTER,
                        format!("{:02}", orig_idx + 1),
                        egui::FontId::monospace(11.0),
                        theme.text_faint,
                    );
                }

                // 2. Rounded Thumbnail Artwork
                let thumb_sz = row_h - 16.0;
                let (art_rect, _) =
                    ui.allocate_exact_size(Vec2::splat(thumb_sz), Sense::hover());
                app.media.paint_track_artwork(
                    ui,
                    art_rect,
                    9.0,
                    Some(track),
                    theme,
                    false,
                );

                ui.add_space(6.0);

                // 3. Primary Title + Artist + Album/Author Metadata
                let right_zone_w = (row_w * 0.32).clamp(150.0, 260.0);
                let text_zone_w = (ui.available_width() - right_zone_w - 8.0).max(120.0);

                ui.allocate_ui_with_layout(
                    Vec2::new(text_zone_w, row_h - 14.0),
                    egui::Layout::top_down(egui::Align::LEFT),
                    |ui| {
                        ui.add_space(if app.config.compact_density { 2.0 } else { 4.0 });
                        ui.add(
                            egui::Label::new(
                                RichText::new(track.display_title())
                                    .size(14.0)
                                    .strong()
                                    .color(if is_current {
                                        theme.accent
                                    } else {
                                        theme.text
                                    }),
                            )
                            .truncate(),
                        );

                        let mut detail_parts = vec![track.display_artists().to_string()];
                        if let Some(album) = track.display_album() {
                            detail_parts.push(album.to_string());
                        }
                        if let Some(meta) = app.media.get_metadata(&track.video_id) {
                            if let Some(author) = &meta.author_name {
                                if !track.display_artists().contains(author.as_str()) {
                                    detail_parts.push(author.clone());
                                }
                            }
                        }

                        ui.add(
                            egui::Label::new(
                                RichText::new(detail_parts.join(" · "))
                                    .size(12.0)
                                    .color(theme.text_dim),
                            )
                            .truncate(),
                        );
                    },
                );

                // 4. Right Metadata Badges, Duration & Tactile Play Action
                ui.with_layout(egui::Layout::right_to_left(egui::Align::Center), |ui| {
                    if is_loading {
                        let (sr, _) = ui.allocate_exact_size(Vec2::splat(32.0), Sense::hover());
                        ui.painter().circle_filled(sr.center(), 16.0, theme.accent_soft);
                        ui.allocate_new_ui(egui::UiBuilder::new().max_rect(sr.shrink(7.0)), |ui| {
                            ui.spinner();
                        });
                    } else {
                        let btn_icon = if is_playing {
                            IconKind::Pause
                        } else {
                            IconKind::Play
                        };
                        if glass_icon_button(
                            ui,
                            Vec2::splat(32.0),
                            btn_icon,
                            theme,
                            is_current,
                            is_current,
                            if is_playing { "Pause" } else { "Play Track" },
                        )
                        .clicked()
                        {
                            play_clicked = true;
                        }
                    }

                    ui.add_space(4.0);

                    if ui
                        .add(
                            egui::Button::new(
                                RichText::new("Save").size(11.0).color(theme.text_dim),
                            )
                            .min_size(Vec2::new(46.0, 24.0))
                            .fill(with_alpha(theme.glass_recessed, 120))
                            .stroke(Stroke::new(1.0_f32, theme.border))
                            .rounding(Rounding::same(9.0)),
                        )
                        .on_hover_text("Download this song")
                        .clicked()
                    {
                        download_clicked = true;
                    }

                    paint_badge(
                        ui,
                        &track.duration_str(),
                        theme.text_dim,
                        theme.glass_base,
                        theme.border,
                        true,
                    );

                    if let Some(cache) = app.media.local_cache_for(&track.video_id) {
                        let (cr, _) = ui.allocate_exact_size(Vec2::splat(16.0), Sense::hover());
                        paint_icon(
                            ui.painter(),
                            cr.center(),
                            12.0,
                            IconKind::Cached,
                            theme.success,
                        );
                        paint_badge(
                            ui,
                            &cache.ext,
                            theme.success,
                            with_alpha(theme.success, 24),
                            with_alpha(theme.success, 88),
                            true,
                        );
                    } else if is_loading {
                        paint_badge(
                            ui,
                            "RESOLVING",
                            theme.accent,
                            theme.accent_soft,
                            theme.accent_border,
                            true,
                        );
                    } else if is_current {
                        paint_badge(
                            ui,
                            "ACTIVE",
                            theme.accent,
                            theme.accent_soft,
                            theme.accent_border,
                            true,
                        );
                    }
                });
            });
        },
    );

    if download_clicked {
        app.send_cmd(DaemonCommand::Download {
            video_id: track.video_id.clone(),
        });
        app.toast(
            ToastKind::Info,
            "Download started. Playback keeps streaming.",
        );
        return;
    }

    if play_clicked {
        app.selected_index = orig_idx;
        if is_current {
            app.send_cmd(DaemonCommand::Toggle);
        } else {
            app.play_track(ui.ctx(), track.clone());
        }
    } else if row_resp.clicked() {
        app.selected_index = orig_idx;
        app.media.ensure_metadata(ui.ctx(), track);
        app.play_track(ui.ctx(), track.clone());
    }
}

fn fade_theme(theme: &ThemeTokens, alpha: f32) -> ThemeTokens {
    let scale = |c: Color32| with_alpha(c, ((c.a() as f32) * alpha).round() as u8);
    let mut out = theme.clone();
    out.glass_base = scale(out.glass_base);
    out.glass_elevated = scale(out.glass_elevated);
    out.glass_recessed = scale(out.glass_recessed);
    out.glass_sheen_top = scale(out.glass_sheen_top);
    out.rim_highlight = scale(out.rim_highlight);
    out.border = scale(out.border);
    out.border_strong = scale(out.border_strong);
    out.shadow = scale(out.shadow);
    out.text = scale(out.text);
    out.text_dim = scale(out.text_dim);
    out.text_faint = scale(out.text_faint);
    out.accent = scale(out.accent);
    out.accent_soft = scale(out.accent_soft);
    out.accent_border = scale(out.accent_border);
    out.success = scale(out.success);
    out.warning = scale(out.warning);
    out.danger = scale(out.danger);
    out
}
