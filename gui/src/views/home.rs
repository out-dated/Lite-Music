//! Home screen: a calm page of listening history tiles. Cover art with the
//! name under it. No card frames and no busy rows.

use eframe::egui::{self, Color32, Pos2, Rect, RichText, Rounding, Sense, Stroke, Vec2};

use crate::app::LiteMusicApp;
use crate::glass::{paint_icon, IconKind};
use crate::model::Track;
use crate::theme::{with_alpha, ThemeTokens};

const PROMPTS: [&str; 6] = [
    "Phonk",
    "Funk",
    "Daft Punk",
    "Nujabes",
    "Tame Impala",
    "Lo-fi",
];

pub fn render(app: &mut LiteMusicApp, ui: &mut egui::Ui, theme: &ThemeTokens) {
    let out = egui::ScrollArea::vertical()
        .id_salt("home_scroll")
        .auto_shrink([false, false])
        .show(ui, |ui| {
            ui.add_space(4.0);

            if app.config.feed_enabled {
                render_feed(app, ui, theme);
            }

            if app.recent_tracks.is_empty() {
                ui.label(
                    RichText::new("Jump back in")
                        .size(26.0)
                        .strong()
                        .color(theme.text),
                );
                ui.add_space(4.0);
                ui.label(
                    RichText::new("Play a song and it shows up here.")
                        .size(13.0)
                        .color(theme.text_dim),
                );
                ui.add_space(16.0);
                ui.horizontal_wrapped(|ui| {
                    ui.spacing_mut().item_spacing = Vec2::new(8.0, 8.0);
                    for prompt in PROMPTS {
                        let chip = ui.add(
                            egui::Button::new(
                                RichText::new(prompt).size(13.0).color(theme.text),
                            )
                            .fill(with_alpha(theme.glass_elevated, 190))
                            .stroke(Stroke::new(1.0_f32, theme.border_strong))
                            .rounding(Rounding::same(18.0)),
                        );
                        if chip.clicked() {
                            app.search_query = prompt.to_string();
                            app.motion.activate_search(true);
                            app.send_search();
                        }
                    }
                });
            } else {
                ui.label(
                    RichText::new("Jump back in")
                        .size(26.0)
                        .strong()
                        .color(theme.text),
                );
                ui.add_space(3.0);
                ui.label(
                    RichText::new("Recently played")
                        .size(12.5)
                        .color(theme.text_dim),
                );
                ui.add_space(16.0);
                let tracks: Vec<Track> = app.recent_tracks.iter().take(14).cloned().collect();
                tile_grid(app, ui, theme, "history", &tracks);
            }

            if !app.local_tracks.is_empty() {
                ui.add_space(6.0);
                let folder = app
                    .config
                    .music_folder
                    .as_deref()
                    .and_then(|p| p.rsplit('/').next())
                    .unwrap_or("local files")
                    .to_string();
                ui.label(
                    RichText::new("My folder")
                        .size(20.0)
                        .strong()
                        .color(theme.text),
                );
                ui.add_space(2.0);
                ui.label(RichText::new(folder).size(12.0).color(theme.text_faint));
                ui.add_space(12.0);
                let tracks: Vec<Track> = app.local_tracks.iter().take(8).cloned().collect();
                tile_grid(app, ui, theme, "folder", &tracks);
            }

            // Room for the search capsule at the bottom.
            ui.add_space(86.0);
        });

    // Near the bottom: ask YouTube for the next songs. The feed never ends.
    let near_bottom =
        out.state.offset.y + out.inner_rect.height() >= out.content_size.y - 360.0;
    if near_bottom {
        app.request_more_feed();
    }
}

/// The YouTube suggestion feed. It shows every song the answers hold, and
/// more songs arrive while the page scrolls down.
fn render_feed(app: &mut LiteMusicApp, ui: &mut egui::Ui, theme: &ThemeTokens) {
    ui.label(
        RichText::new("For you")
            .size(26.0)
            .strong()
            .color(theme.text),
    );
    ui.add_space(3.0);
    let subtitle = if app.feed.is_empty() {
        if app.feed_pending.is_some() {
            "Finding songs from your listening…".to_string()
        } else {
            "Play a song and the feed starts.".to_string()
        }
    } else {
        format!("{} songs · suggested by YouTube", app.feed.len())
    };
    ui.label(RichText::new(subtitle).size(12.5).color(theme.text_dim));
    ui.add_space(16.0);

    if !app.feed.is_empty() {
        // Move the list out for the draw, so no song is cloned per frame.
        let tracks = std::mem::take(&mut app.feed);
        tile_grid(app, ui, theme, "feed", &tracks);
        app.feed = tracks;
    }

    if app.feed_pending.is_some() {
        ui.label(
            RichText::new("Loading more songs…")
                .size(12.0)
                .color(theme.text_dim),
        );
    } else if !app.feed.is_empty() {
        ui.label(
            RichText::new("More songs load as you scroll down.")
                .size(12.0)
                .color(theme.text_faint),
        );
    }
    ui.add_space(22.0);
}

fn tile_grid(
    app: &mut LiteMusicApp,
    ui: &mut egui::Ui,
    theme: &ThemeTokens,
    prefix: &str,
    tracks: &[Track],
) {
    let avail_w = ui.available_width();
    let gap = 14.0;
    let cols = (((avail_w + gap) / (138.0 + gap)).floor() as usize).clamp(2, 7);
    let tile_w = ((avail_w - gap * (cols - 1) as f32) / cols as f32).max(96.0);
    let art = (tile_w - 4.0).max(80.0);
    let row_h = art + 48.0;
    let clip = ui.clip_rect();
    for (row, chunk) in tracks.chunks(cols).enumerate() {
        let top = ui.cursor().top();
        let bottom = top + row_h;
        // Off-screen rows keep their space but draw nothing. A long feed
        // stays cheap on slow machines.
        if bottom < clip.top() - 240.0 || top > clip.bottom() + 240.0 {
            ui.allocate_space(Vec2::new(avail_w, row_h));
            ui.add_space(16.0);
            continue;
        }
        ui.push_id((prefix, row), |ui| {
            ui.horizontal(|ui| {
                ui.spacing_mut().item_spacing.x = gap;
                for track in chunk {
                    tile(app, ui, theme, track, tile_w);
                }
            });
        });
        ui.add_space(16.0);
    }
}

/// One cover tile: picture, then name and artist under it. The cover lifts a
/// little on hover and shows a play button.
fn tile(app: &mut LiteMusicApp, ui: &mut egui::Ui, theme: &ThemeTokens, track: &Track, width: f32) {
    let art = (width - 4.0).max(80.0);
    let (rect, resp) = ui.allocate_exact_size(Vec2::new(width, art + 48.0), Sense::click());
    let hovered = resp.hovered();
    let is_current = app
        .current_track
        .as_ref()
        .map(|c| c.video_id == track.video_id)
        .unwrap_or(false);

    let grow = if hovered { 2.5 } else { 0.0 };
    let art_rect = Rect::from_min_size(rect.min, Vec2::splat(art))
        .shrink(-grow)
        .translate(Vec2::new(0.0, -grow * 0.5));

    if hovered {
        ui.painter().rect_filled(
            art_rect.translate(Vec2::new(0.0, 5.0)).expand(2.0),
            Rounding::same(15.0),
            with_alpha(theme.shadow, 70),
        );
    }
    app.media
        .paint_track_artwork(ui, art_rect, 12.0, Some(track), theme, false);

    if hovered {
        ui.painter().rect_filled(
            art_rect,
            Rounding::same(12.0),
            with_alpha(Color32::BLACK, 72),
        );
        let c = art_rect.center();
        ui.painter().circle_filled(c, 24.0, theme.accent);
        paint_icon(
            ui.painter(),
            c,
            20.0,
            IconKind::Play,
            if theme.dark {
                Color32::from_rgb(8, 12, 20)
            } else {
                Color32::WHITE
            },
        );
    }

    let text_top = art_rect.bottom() + grow * 0.5 + 8.0;
    let text_rect = Rect::from_min_max(
        Pos2::new(rect.left() + 2.0, text_top),
        Pos2::new(rect.right() - 2.0, rect.bottom()),
    );
    ui.allocate_new_ui(
        egui::UiBuilder::new()
            .max_rect(text_rect)
            .layout(egui::Layout::top_down(egui::Align::LEFT)),
        |ui| {
            ui.set_clip_rect(text_rect.expand2(Vec2::new(0.0, 2.0)));
            ui.add(
                egui::Label::new(
                    RichText::new(track.display_title())
                        .size(13.0)
                        .strong()
                        .color(if is_current || hovered {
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
                        .size(11.5)
                        .color(theme.text_dim),
                )
                .truncate(),
            );
        },
    );

    if resp.clicked() {
        app.play_track(ui.ctx(), track.clone());
    }
}
