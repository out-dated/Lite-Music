//! Core application state, daemon event loop, keyboard shortcuts, and frame orchestration.

use std::sync::Arc;
use std::time::Instant;

use eframe::egui;

use crate::daemon::{DaemonClient, DaemonCommand, DaemonEvent};
use crate::glass::{paint_backdrop, SurfaceGrain};
use crate::metadata::MediaFetcher;
use crate::model::{
    BridgeState, DspSettings, PlaybackStatus, SearchFilter, SearchState, SuggestData, Toast,
    ToastKind, Track,
};
use crate::motion::MotionState;
use crate::theme::{GuiConfig, ThemeId, ThemeTokens};
use crate::views;

pub struct LiteMusicApp {
    pub daemon: Arc<DaemonClient>,
    pub bridge_state: BridgeState,
    pub bridge_error: String,

    // Playback state mirrored from daemon snapshots
    pub status: PlaybackStatus,
    pub position_ms: i64,
    pub duration_ms: i64,
    pub volume: i32,
    pub unmuted_volume: i32,
    pub current_track: Option<Track>,
    pub queue: Vec<Track>,
    pub queue_index: usize,
    pub playback_error: String,
    pub status_banner: String,

    // Search & discovery state
    pub search_query: String,
    pub committed_query: String,
    pub full_search_committed: bool,
    pub search_results: Vec<Track>,
    pub search_state: SearchState,
    pub search_error: String,
    pub search_filter: SearchFilter,
    pub suggestions: Option<SuggestData>,
    pub selected_index: usize,
    pub recent_tracks: Vec<Track>,

    // DSP & Preferences
    pub dsp_open: bool,
    pub dsp: DspSettings,
    pub prefs_open: bool,
    pub config: GuiConfig,

    // Async media/metadata & rendering helpers
    pub media: MediaFetcher,
    pub motion: MotionState,
    pub native_glass: bool,
    pub grain: Option<SurfaceGrain>,
    pub toasts: Vec<Toast>,
    pub last_applied_theme: Option<(ThemeId, bool)>,
    fullscreen: bool,
    resume_video: String,
    resume_slot: i64,
}

impl LiteMusicApp {
    pub fn new(cc: &eframe::CreationContext<'_>) -> Self {
        let config = GuiConfig::load();
        let native_glass = std::env::var_os("LITEMUSIC_NO_GLASS").is_none()
            && crate::macos::install_window_glass(cc);
        let theme = ThemeTokens::for_id(config.theme);
        theme.apply_to_egui(&cc.egui_ctx, config.compact_density);

        let daemon = Arc::new(DaemonClient::new());
        let mut bridge_state = BridgeState::Starting;
        let mut bridge_error = String::new();

        if let Err(err) = daemon.start(cc.egui_ctx.clone()) {
            bridge_state = BridgeState::Error;
            bridge_error = format!("{err:#}");
        }

        let mut app = Self {
            daemon,
            bridge_state,
            bridge_error: bridge_error.clone(),
            status: PlaybackStatus::Idle,
            position_ms: 0,
            duration_ms: 0,
            volume: 60,
            unmuted_volume: 60,
            current_track: None,
            queue: Vec::new(),
            queue_index: 0,
            playback_error: String::new(),
            status_banner: String::new(),
            search_query: String::new(),
            committed_query: String::new(),
            full_search_committed: false,
            search_results: Vec::new(),
            search_state: SearchState::Idle,
            search_error: String::new(),
            search_filter: SearchFilter::All,
            suggestions: None,
            selected_index: 0,
            recent_tracks: load_history(),
            dsp_open: false,
            dsp: DspSettings::default(),
            prefs_open: false,
            last_applied_theme: Some((config.theme, config.compact_density)),
            config,
            media: MediaFetcher::new(),
            motion: MotionState::default(),
            native_glass,
            grain: Some(SurfaceGrain::new(&cc.egui_ctx)),
            toasts: Vec::new(),
            fullscreen: false,
            resume_video: String::new(),
            resume_slot: -1,
        };

        // Reopen the last song, paused where the user left it.
        if let Some(saved) = load_resume() {
            app.status = PlaybackStatus::Paused;
            app.position_ms = saved.position_ms;
            app.duration_ms = saved.track.duration_ms;
            app.queue = vec![saved.track.clone()];
            app.current_track = Some(saved.track.clone());
            app.resume_video = saved.track.video_id.clone();
            app.resume_slot = saved.position_ms / 4000;
            let _ = app.daemon.send(DaemonCommand::Play {
                id: app.daemon.next_search_id(),
                video_id: saved.track.video_id.clone(),
                track: saved.track,
                start_ms: saved.position_ms,
                paused: true,
            });
        }

        if !bridge_error.is_empty() {
            app.toast(ToastKind::Error, format!("Backend unavailable: {bridge_error}"));
        }

        app
    }

    pub fn theme(&self) -> ThemeTokens {
        ThemeTokens::for_id(self.config.theme)
    }

    pub fn toast(&mut self, kind: ToastKind, message: impl Into<String>) {
        self.toasts.push(Toast {
            kind,
            message: message.into(),
            created: Instant::now(),
        });
        if self.toasts.len() > 5 {
            self.toasts.remove(0);
        }
    }

    pub fn handle_daemon_events(&mut self, ctx: &egui::Context) {
        for event in self.daemon.poll_events() {
            match event {
                DaemonEvent::Ready { .. } => {
                    self.bridge_state = BridgeState::Online;
                    self.bridge_error.clear();
                }
                DaemonEvent::Snapshot {
                    status,
                    position_ms,
                    duration_ms,
                    volume,
                    index,
                    queue_count: _,
                    error,
                    track,
                } => {
                    self.bridge_state = BridgeState::Online;
                    self.status = PlaybackStatus::from(status.as_str());
                    self.position_ms = position_ms;
                    self.duration_ms = duration_ms;
                    self.volume = volume;
                    if volume > 0 {
                        self.unmuted_volume = volume;
                    }
                    self.queue_index = index;
                    self.playback_error = error;
                    if let Some(ref t) = track {
                        self.media.ensure_artwork(ctx, t);
                        self.media.ensure_metadata(ctx, t);
                        self.record_recent_track(t);
                    }
                    // Keep the restored song on screen while it loads.
                    if track.is_some() {
                        self.current_track = track;
                    }
                    self.maybe_save_resume();
                }
                DaemonEvent::Queue {
                    tracks,
                    count: _,
                    index,
                } => {
                    for t in tracks.iter().take(12) {
                        self.media.ensure_artwork(ctx, t);
                    }
                    self.queue = tracks;
                    self.queue_index = index;
                }
                DaemonEvent::TrackList {
                    id: _,
                    query,
                    tracks,
                } => {
                    for t in tracks.iter().take(24) {
                        self.media.ensure_artwork(ctx, t);
                    }
                    if let Some(first) = tracks.first() {
                        self.media.ensure_metadata(ctx, first);
                    }
                    self.committed_query = query;
                    self.full_search_committed = true;
                    if let Some(first) = tracks.first() {
                        let _ = self.daemon.send(DaemonCommand::Prefetch {
                            video_id: first.video_id.clone(),
                        });
                    }
                    self.search_results = tracks;
                    self.search_state = SearchState::Ready;
                    self.search_error.clear();
                    self.selected_index = 0;
                    self.status_banner.clear();
                }
                DaemonEvent::Suggest {
                    query,
                    queries,
                    tracks,
                } => {
                    let q_trim = query.trim();
                    let input_trim = self.search_query.trim();
                    if q_trim.eq_ignore_ascii_case(input_trim)
                        || input_trim.starts_with(q_trim)
                    {
                        for t in tracks.iter().take(12) {
                            self.media.ensure_artwork(ctx, t);
                        }
                        if let Some(first) = tracks.first() {
                            self.media.ensure_metadata(ctx, first);
                        }

                        // Populate main results list live without requiring Enter!
                        let already_full_for_same = self.full_search_committed
                            && self.committed_query.trim().eq_ignore_ascii_case(q_trim);
                        if !already_full_for_same && !tracks.is_empty() {
                            self.search_results = tracks.clone();
                            self.committed_query = query.clone();
                            self.search_state = SearchState::Ready;
                            self.search_error.clear();
                            self.selected_index = 0;
                        } else if !already_full_for_same && self.search_state == SearchState::Loading {
                            self.search_state = SearchState::Ready;
                        }

                        self.suggestions = Some(SuggestData {
                            query,
                            queries,
                            tracks,
                        });
                    }
                }
                DaemonEvent::Dsp {
                    bass_db,
                    gain_db,
                    normalize,
                    speed,
                    pitch_semitones,
                } => {
                    self.dsp = DspSettings {
                        bass_db,
                        gain_db,
                        normalize: normalize != 0,
                        speed,
                        pitch_semitones,
                    };
                }
                DaemonEvent::Status { message } => {
                    self.status_banner = message.clone();
                    if message.to_lowercase().contains("download") {
                        self.toast(ToastKind::Success, message);
                    } else if message.contains("not saved") {
                        self.toast(ToastKind::Info, message);
                    }
                }
                DaemonEvent::Error {
                    id: _,
                    code,
                    message,
                    video_id: _,
                } => {
                    self.status_banner.clear();
                    if code == "login_required" {
                        self.toast(
                            ToastKind::Error,
                            "Sign in required by YouTube for this track",
                        );
                    } else if code == "ytdlp_missing" {
                        self.toast(
                            ToastKind::Error,
                            "yt-dlp not found in PATH or ~/.local/bin",
                        );
                    } else if code == "search_failed" || code == "resolve_failed" {
                        self.search_state = SearchState::Error;
                        self.search_error = message.clone();
                        self.toast(ToastKind::Error, message);
                    } else {
                        self.toast(ToastKind::Error, message);
                    }
                }
                DaemonEvent::Disconnected => {
                    if self.bridge_state != BridgeState::Error {
                        self.bridge_state = BridgeState::Offline;
                        self.status_banner.clear();
                    }
                }
            }
        }
    }

    /// Keep the last song and its position on disk, at most every 4 s.
    fn maybe_save_resume(&mut self) {
        let Some(track) = self.current_track.clone() else {
            return;
        };
        let slot = self.position_ms / 4000;
        if track.video_id == self.resume_video && slot == self.resume_slot {
            return;
        }
        self.resume_video = track.video_id.clone();
        self.resume_slot = slot;
        save_resume(&track, self.position_ms);
    }

    fn record_recent_track(&mut self, track: &Track) {
        if track.video_id.is_empty() {
            return;
        }
        self.recent_tracks.retain(|t| t.video_id != track.video_id);
        self.recent_tracks.insert(0, track.clone());
        if self.recent_tracks.len() > 8 {
            self.recent_tracks.truncate(8);
        }
        save_history(&self.recent_tracks);
    }

    pub fn send_search(&mut self) {
        let query = self.search_query.trim().to_string();
        if query.is_empty() {
            return;
        }
        self.motion.activate_search(false);
        self.search_state = SearchState::Loading;
        self.search_error.clear();
        self.committed_query = query.clone();
        self.full_search_committed = true;
        let id = self.daemon.next_search_id();
        if let Err(err) = self.daemon.send(DaemonCommand::Search { id, query }) {
            self.search_state = SearchState::Error;
            self.search_error = format!("Search unavailable: {err}");
        }
    }

    pub fn send_suggest(&mut self) {
        let trimmed = self.search_query.trim();
        if trimmed.is_empty() {
            self.suggestions = None;
            self.search_results.clear();
            self.committed_query.clear();
            self.full_search_committed = false;
            self.search_state = SearchState::Idle;
            return;
        }
        self.full_search_committed = false;
        if self.search_results.is_empty()
            || !self.committed_query.trim().eq_ignore_ascii_case(trimmed)
        {
            self.search_state = SearchState::Loading;
        }
        let _ = self.daemon.send(DaemonCommand::Suggest {
            query: self.search_query.clone(),
        });
    }

    pub fn play_track(&mut self, ctx: &egui::Context, track: Track) {
        self.media.ensure_artwork(ctx, &track);
        self.media.ensure_metadata(ctx, &track);
        self.record_recent_track(&track);

        // Instant optimistic UI feedback so controls react immediately on click
        self.status = PlaybackStatus::Loading;
        self.position_ms = 0;
        self.duration_ms = track.duration_ms;
        self.playback_error.clear();
        self.status_banner = "Resolving audio...".to_string();
        self.current_track = Some(track.clone());

        if let Some(idx) = self
            .queue
            .iter()
            .position(|q| q.video_id == track.video_id)
        {
            self.queue_index = idx;
            if let Err(err) = self.daemon.send(DaemonCommand::PlayIndex { index: idx }) {
                self.toast(ToastKind::Error, format!("Playback error: {err}"));
            }
            return;
        }

        let id = self.daemon.next_search_id();
        if let Err(err) = self.daemon.send(DaemonCommand::Play {
            id,
            video_id: track.video_id.clone(),
            track,
            start_ms: 0,
            paused: false,
        }) {
            self.toast(ToastKind::Error, format!("Playback error: {err}"));
        }
    }

    pub fn send_cmd(&mut self, cmd: DaemonCommand) {
        if let Err(err) = self.daemon.send(cmd) {
            self.toast(ToastKind::Error, format!("Daemon command failed: {err}"));
        }
    }

    pub fn filtered_results(&self) -> Vec<(usize, Track)> {
        self.search_results
            .iter()
            .enumerate()
            .filter(|(_, t)| {
                let is_cached = self.media.local_cache_for(&t.video_id).is_some();
                self.search_filter.matches(t, is_cached)
            })
            .map(|(idx, t)| (idx, t.clone()))
            .collect()
    }

    fn handle_keyboard(&mut self, ctx: &egui::Context) {
        let wants_text = ctx.wants_keyboard_input();

        if ctx.input(|i| i.key_pressed(egui::Key::Escape)) {
            if self.dsp_open {
                self.dsp_open = false;
                return;
            }
            if self.prefs_open {
                self.prefs_open = false;
                return;
            }
            if self.motion.is_search_active() {
                self.motion.collapse_search();
                ctx.memory_mut(|m| {
                    if let Some(id) = m.focused() {
                        m.surrender_focus(id);
                    }
                });
                return;
            }
        }

        // `/` activates search and slides the lower-mid bar smoothly upward
        if !wants_text && ctx.input(|i| i.key_pressed(egui::Key::Slash)) {
            self.motion.activate_search(true);
            return;
        }

        // Space toggles play/pause when not typing in search
        if !wants_text && ctx.input(|i| i.key_pressed(egui::Key::Space)) {
            self.send_cmd(DaemonCommand::Toggle);
            return;
        }

        // Left / Right jump 10 s, Up / Down change the volume.
        if !wants_text && self.current_track.is_some() {
            let step = if ctx.input(|i| i.modifiers.shift) { 30_000 } else { 10_000 };
            if ctx.input(|i| i.key_pressed(egui::Key::ArrowLeft)) {
                let target = (self.position_ms - step).max(0);
                self.send_cmd(DaemonCommand::Seek {
                    position_ms: target,
                });
            }
            if ctx.input(|i| i.key_pressed(egui::Key::ArrowRight)) {
                let target = self.position_ms + step;
                self.send_cmd(DaemonCommand::Seek {
                    position_ms: target,
                });
            }
            let nav_down = (ctx.input(|i| i.key_pressed(egui::Key::ArrowDown)),
                ctx.input(|i| i.key_pressed(egui::Key::ArrowUp)));
            if !self.motion.is_search_active() {
                if nav_down.0 {
                    self.send_cmd(DaemonCommand::Volume {
                        volume: (self.volume - 5).max(0),
                    });
                }
                if nav_down.1 {
                    self.send_cmd(DaemonCommand::Volume {
                        volume: (self.volume + 5).min(100),
                    });
                }
            }
        }

        // Arrow navigation inside active search results
        if self.motion.is_search_active() && !self.search_results.is_empty() {
            let filtered = self.filtered_results();
            if !filtered.is_empty() {
                if ctx.input(|i| i.key_pressed(egui::Key::ArrowDown)) {
                    let pos = filtered
                        .iter()
                        .position(|(idx, _)| *idx == self.selected_index)
                        .unwrap_or(0);
                    let next = (pos + 1).min(filtered.len() - 1);
                    self.selected_index = filtered[next].0;
                    let selected_track = &filtered[next].1;
                    self.media.ensure_metadata(ctx, selected_track);
                    if wants_text
                        && self.committed_query.trim().eq_ignore_ascii_case(self.search_query.trim())
                    {
                        ctx.memory_mut(|m| {
                            if let Some(id) = m.focused() {
                                m.surrender_focus(id);
                            }
                        });
                    }
                } else if ctx.input(|i| i.key_pressed(egui::Key::ArrowUp)) {
                    let pos = filtered
                        .iter()
                        .position(|(idx, _)| *idx == self.selected_index)
                        .unwrap_or(0);
                    let prev = pos.saturating_sub(1);
                    self.selected_index = filtered[prev].0;
                    let selected_track = &filtered[prev].1;
                    self.media.ensure_metadata(ctx, selected_track);
                    if wants_text
                        && self.committed_query.trim().eq_ignore_ascii_case(self.search_query.trim())
                    {
                        ctx.memory_mut(|m| {
                            if let Some(id) = m.focused() {
                                m.surrender_focus(id);
                            }
                        });
                    }
                } else if !wants_text && ctx.input(|i| i.key_pressed(egui::Key::Enter)) {
                    if let Some(track) = self.search_results.get(self.selected_index).cloned() {
                        self.play_track(ctx, track);
                    }
                }
            }
        }
    }
}

/// Played tracks are kept on disk, so the main screen can show them again
/// after a restart.
fn history_path() -> Option<std::path::PathBuf> {
    crate::model::config_dir().map(|dir| dir.join("history.json"))
}

fn load_history() -> Vec<Track> {
    let Some(path) = history_path() else {
        return Vec::new();
    };
    std::fs::read_to_string(path)
        .ok()
        .and_then(|text| serde_json::from_str::<Vec<Track>>(&text).ok())
        .map(|mut tracks| {
            tracks.truncate(8);
            tracks
        })
        .unwrap_or_default()
}

fn save_history(tracks: &[Track]) {
    let Some(path) = history_path() else {
        return;
    };
    if let Some(dir) = path.parent() {
        let _ = std::fs::create_dir_all(dir);
    }
    if let Ok(text) = serde_json::to_string_pretty(tracks) {
        let _ = std::fs::write(path, text);
    }
}

#[derive(serde::Serialize, serde::Deserialize)]
struct Resumable {
    track: Track,
    position_ms: i64,
}

fn resume_path() -> Option<std::path::PathBuf> {
    crate::model::config_dir().map(|dir| dir.join("now-playing.json"))
}

fn load_resume() -> Option<Resumable> {
    let path = resume_path()?;
    serde_json::from_str(&std::fs::read_to_string(path).ok()?).ok()
}

fn save_resume(track: &Track, position_ms: i64) {
    let Some(path) = resume_path() else {
        return;
    };
    let state = Resumable {
        track: track.clone(),
        position_ms,
    };
    if let Ok(text) = serde_json::to_string(&state) {
        let _ = std::fs::write(path, text);
    }
}

/// Debug aid: `LITEMUSIC_SHOT=1` saves one frame to /tmp/lm-shot.ppm.
fn debug_screenshot(ctx: &egui::Context) {
    use std::sync::atomic::{AtomicUsize, Ordering};
    static FRAMES: AtomicUsize = AtomicUsize::new(0);
    if std::env::var_os("LITEMUSIC_SHOT").is_none() {
        return;
    }
    let n = FRAMES.fetch_add(1, Ordering::Relaxed);
    if n == 3 {
        ctx.send_viewport_cmd(egui::ViewportCommand::Screenshot(Default::default()));
    }
    let shot = ctx.input(|i| {
        i.events.iter().find_map(|e| match e {
            egui::Event::Screenshot { image, .. } => Some(image.clone()),
            _ => None,
        })
    });
    if let Some(img) = shot {
        let [w, h] = img.size;
        let mut out = format!("P6\n{} {}\n255\n", w, h).into_bytes();
        for p in &img.pixels {
            out.extend_from_slice(&[p.r(), p.g(), p.b()]);
        }
        let _ = std::fs::write("/tmp/lm-shot.ppm", out);
    }
}

impl eframe::App for LiteMusicApp {
    fn update(&mut self, ctx: &egui::Context, _frame: &mut eframe::Frame) {
        debug_screenshot(ctx);
        // Re-apply egui style only when theme or density changes
        let desired = (self.config.theme, self.config.compact_density);
        if self.last_applied_theme != Some(desired) {
            self.theme().apply_to_egui(ctx, self.config.compact_density);
            self.last_applied_theme = Some(desired);
        }

        self.handle_daemon_events(ctx);
        self.media.poll(ctx);
        self.handle_keyboard(ctx);

        // Sync artwork ambient tint target
        let target_tint = if self.config.dynamic_artwork_tint {
            self.current_track
                .as_ref()
                .and_then(|t| self.media.get_artwork(&t.video_id))
                .and_then(|art| art.accent_color)
        } else {
            None
        };
        self.motion.set_target_artwork_tint(target_tint);
        self.motion.step(
            ctx,
            self.config.reduce_motion,
            self.status == PlaybackStatus::Playing,
        );

        let theme = self.theme();
        let active_tint = if self.config.dynamic_artwork_tint {
            Some(self.motion.current_tint(theme.bg_ambient))
        } else {
            None
        };

        // In full screen there is no desktop to blur, so the app paints its
        // own opaque glass colour instead of showing black.
        let fullscreen = ctx.input(|i| i.viewport().fullscreen.unwrap_or(false));
        if fullscreen != self.fullscreen {
            self.fullscreen = fullscreen;
            crate::macos::set_window_blur(!fullscreen);
        }

        // Paint atmospheric liquid-glass backdrop across entire viewport
        let screen_rect = ctx.screen_rect();
        if let Some(grain) = &self.grain {
            let bg_painter = ctx.layer_painter(egui::LayerId::background());
            if fullscreen {
                bg_painter.rect_filled(screen_rect, egui::Rounding::ZERO, theme.bg_bottom);
            }
            paint_backdrop(
                &bg_painter,
                screen_rect,
                &theme,
                grain,
                active_tint,
                self.native_glass && !fullscreen,
            );
        }

        // Chrome & panels
        views::top_bar::render(self, ctx, &theme);
        views::player_bar::render(self, ctx, &theme);
        views::queue::render(self, ctx, &theme);
        views::stage::render(self, ctx, &theme);
        views::overlays::render_dsp_window(self, ctx, &theme);
        views::overlays::render_prefs_window(self, ctx, &theme);
        views::overlays::render_toasts(self, ctx, &theme);

        // No idle repaint: the glass is costly, so draw only on input or animation.
    }

    fn clear_color(&self, _visuals: &egui::Visuals) -> [f32; 4] {
        // Fully transparent: the NSVisualEffectView behind the GL surface
        // supplies the blurred wallpaper.
        [0.0, 0.0, 0.0, 0.0]
    }

    fn on_exit(&mut self, _gl: Option<&eframe::glow::Context>) {
        self.maybe_save_resume();
        self.config.save();
        self.daemon.shutdown();
    }
}
