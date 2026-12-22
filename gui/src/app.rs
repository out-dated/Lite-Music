//! Core application state, daemon event loop, keyboard shortcuts, and frame orchestration.

use std::collections::{HashSet, VecDeque};
use std::path::{Path, PathBuf};
use std::sync::Arc;
use std::time::{Duration, Instant};

use eframe::egui;

use crate::daemon::{DaemonClient, DaemonCommand, DaemonEvent};
use crate::glass::{paint_backdrop, SurfaceGrain};
use crate::metadata::MediaFetcher;
use crate::model::{
    BridgeState, DspSettings, LyricLine, PlaybackStatus, SearchFilter, SearchState, SuggestData,
    Toast, ToastKind, Track,
};
use crate::motion::{ease_out_cubic, MotionState};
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
    /// True shows the home page; false shows the full player page.
    pub show_home: bool,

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

    // Feed from listening habits, and the user's local music folder
    pub feed: Vec<Track>,
    pub feed_state: SearchState,
    pub(crate) feed_queue: VecDeque<String>,
    pub(crate) feed_seen: HashSet<String>,
    pub(crate) feed_pending: Option<(String, Instant)>,
    pub(crate) feed_backoff_until: Option<Instant>,
    pub local_tracks: Vec<Track>,
    pub local_state: SearchState,

    // Lyrics from public services (LRCLIB with a plain-text fallback)
    pub lyrics: Vec<LyricLine>,
    pub lyrics_state: SearchState,
    pub lyrics_open: bool,
    pub lyrics_source: String,
    pub lyrics_synced: bool,
    lyrics_for: String,
    pub lyrics_last_active: i64,

    // DSP & Preferences
    pub dsp_open: bool,
    pub dsp: DspSettings,
    pub prefs_open: bool,
    pub config: GuiConfig,
    // Discord Rich Presence (stored and driven by the local server)
    pub discord_enabled: bool,
    pub discord_connected: bool,
    pub discord_client_id: String,
    pub discord_id_edit: String,
    pub discord_id_dirty: bool,

    // Async media/metadata & rendering helpers
    pub media: MediaFetcher,
    pub motion: MotionState,
    /// Palette cross-fade state for a clean theme change.
    theme_from: ThemeTokens,
    theme_to: ThemeTokens,
    theme_blend: f32,
    theme_target: ThemeId,
    /// Sleep timer deadline, if a timer is active.
    pub sleep_until: Option<Instant>,
    /// Length of the active sleep timer in minutes (0 = off).
    pub sleep_minutes: u32,
    /// True while the native window blur is active (used for the backdrop style).
    pub native_glass: bool,
    /// True on older or small machines: drops the grain pass and slows the
    /// equalizer clock so the window stays responsive.
    pub low_power: bool,
    pub grain: Option<SurfaceGrain>,
    pub toasts: Vec<Toast>,
    pub last_applied_theme: Option<(ThemeId, bool)>,
    fullscreen: bool,
    glass_installed: bool,
    blur_allowed: bool,
    blur_env: bool,
    resume_video: String,
    resume_slot: i64,
}

impl LiteMusicApp {
    pub fn new(cc: &eframe::CreationContext<'_>) -> Self {
        let config = GuiConfig::load();
        let low_power = detect_low_power();
        let glass_installed = std::env::var_os("LITEMUSIC_NO_GLASS").is_none()
            && crate::macos::install_window_glass(cc);
        // The native blur costs a full-window GPU pass per frame. It is off
        // unless the user turns it on in Preferences (or LITEMUSIC_BLUR=1).
        let blur_allowed = std::env::var_os("LITEMUSIC_NO_BLUR").is_none();
        let blur_env = std::env::var_os("LITEMUSIC_BLUR").is_some();
        let native_glass =
            glass_installed && blur_allowed && (config.window_blur || blur_env);
        crate::macos::set_window_blur(native_glass);
        eprintln!("[glass] native blur {}", if native_glass { "on" } else { "off" });
        let theme = ThemeTokens::for_id(config.theme);
        let config_theme = config.theme;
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
            show_home: std::env::var_os("LITEMUSIC_PLAYER").is_none(),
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
            feed: load_feed_cache(),
            feed_state: SearchState::Idle,
            feed_queue: VecDeque::new(),
            feed_seen: HashSet::new(),
            feed_pending: None,
            feed_backoff_until: None,
            local_tracks: Vec::new(),
            local_state: SearchState::Idle,
            lyrics: Vec::new(),
            lyrics_state: SearchState::Idle,
            // LITEMUSIC_LYRICS=1 opens the panel at start (used for screenshots).
            lyrics_open: std::env::var_os("LITEMUSIC_LYRICS").is_some(),
            lyrics_source: String::new(),
            lyrics_synced: false,
            lyrics_for: String::new(),
            lyrics_last_active: -1,
            dsp_open: false,
            dsp: DspSettings::default(),
            prefs_open: false,
            last_applied_theme: Some((config.theme, config.compact_density)),
            config,
            discord_enabled: true,
            discord_connected: false,
            discord_client_id: String::new(),
            discord_id_edit: String::new(),
            discord_id_dirty: false,
            media: MediaFetcher::new(),
            motion: MotionState::default(),
            theme_from: theme.clone(),
            theme_to: theme,
            theme_blend: 1.0,
            theme_target: config_theme,
            sleep_until: None,
            sleep_minutes: 0,
            native_glass,
            low_power,
            // The grain pass is off: it costs a full-window blend each frame
            // and the soft gradient already gives a clean frosted look.
            grain: None,
            toasts: Vec::new(),
            fullscreen: false,
            glass_installed,
            blur_allowed,
            blur_env,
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

        if app.lyrics_open {
            if let Some(track) = app.current_track.clone() {
                app.request_lyrics(&track);
            }
        }

        // Local folders load from the disk quickly, so the list is ready on
        // the first frame with no network wait.
        app.scan_local_folder(&cc.egui_ctx);

        app
    }

    pub fn theme(&self) -> ThemeTokens {
        if self.theme_blend >= 1.0 {
            self.theme_to.clone()
        } else {
            ThemeTokens::lerp(
                &self.theme_from,
                &self.theme_to,
                ease_out_cubic(self.theme_blend),
            )
        }
    }

    /// Set a sleep timer. Zero turns it off. The app pauses at the deadline.
    pub fn set_sleep_timer(&mut self, minutes: u32) {
        if minutes == 0 {
            self.sleep_until = None;
            self.sleep_minutes = 0;
            self.toast(ToastKind::Info, "Sleep timer off".to_string());
        } else {
            self.sleep_until = Some(Instant::now() + Duration::from_secs(minutes as u64 * 60));
            self.sleep_minutes = minutes;
            self.toast(
                ToastKind::Info,
                format!("Sleep timer set for {minutes} minutes"),
            );
        }
    }

    /// Ask YouTube for the first page of the feed.
    pub fn request_feed(&mut self) {
        self.request_more_feed();
    }

    /// Ask for one more page of suggestions. The home page calls this when
    /// the user scrolls near the bottom, so the feed keeps going.
    pub fn request_more_feed(&mut self) {
        if !self.config.feed_enabled || self.feed_pending.is_some() {
            return;
        }
        if let Some(until) = self.feed_backoff_until {
            if Instant::now() < until {
                return;
            }
        }
        if self.feed_queue.is_empty() {
            self.refill_feed_seeds();
        }
        self.send_next_feed_seed();
    }

    fn queue_feed_seed(&mut self, raw: &str) {
        let seed = raw.split_whitespace().collect::<Vec<_>>().join(" ");
        if seed.len() <= 3 {
            return;
        }
        if self.feed_seen.insert(seed.clone()) {
            self.feed_queue.push_back(seed);
        }
    }

    /// Build a new row of seeds from the newest songs when the queue runs dry.
    fn refill_feed_seeds(&mut self) {
        let mut seeds: Vec<String> = Vec::new();
        for track in &self.recent_tracks {
            seeds.push(format!(
                "{} {}",
                track.display_title(),
                track.display_artists()
            ));
        }
        for track in self.feed.iter().rev().take(40) {
            seeds.push(format!(
                "{} {}",
                track.display_title(),
                track.display_artists()
            ));
        }
        for track in self.local_tracks.iter().take(16) {
            seeds.push(format!(
                "{} {}",
                track.display_title(),
                track.display_artists()
            ));
        }
        for prompt in ["Phonk", "Funk", "Daft Punk", "Nujabes", "Tame Impala", "Lo-fi"] {
            seeds.push(prompt.to_string());
        }
        for seed in seeds {
            self.queue_feed_seed(&seed);
        }
        // All seeds are used? Start the rounds again. The feed never ends.
        if self.feed_queue.is_empty() {
            self.feed_seen.clear();
            let first: Vec<String> = self
                .recent_tracks
                .iter()
                .take(8)
                .map(|t| format!("{} {}", t.display_title(), t.display_artists()))
                .chain(
                    ["Phonk", "Funk", "Daft Punk", "Nujabes", "Tame Impala", "Lo-fi"]
                        .iter()
                        .map(|p| p.to_string()),
                )
                .collect();
            for seed in first {
                self.queue_feed_seed(&seed);
            }
        }
    }

    fn send_next_feed_seed(&mut self) {
        let Some(seed) = self.feed_queue.pop_front() else {
            return;
        };
        if self.feed.is_empty() {
            self.feed_state = SearchState::Loading;
        }
        self.feed_pending = Some((seed.clone(), Instant::now()));
        let _ = self.daemon.send(DaemonCommand::Suggest { query: seed });
    }

    /// True when this suggest answer belongs to the feed, not to the search box.
    pub fn is_feed_answer(&self, query: &str) -> bool {
        self.feed_pending
            .as_ref()
            .map(|(seed, _)| seed == query.trim())
            .unwrap_or(false)
    }

    pub fn absorb_feed_answer(
        &mut self,
        ctx: &egui::Context,
        query: &str,
        queries: Vec<String>,
        tracks: Vec<Track>,
    ) {
        if !self.is_feed_answer(query) {
            return;
        }
        self.feed_pending = None;

        let recent: HashSet<String> = self
            .recent_tracks
            .iter()
            .map(|t| t.video_id.clone())
            .collect();
        let mut known: HashSet<String> =
            self.feed.iter().map(|t| t.video_id.clone()).collect();
        let mut added = 0usize;
        for track in tracks {
            if track.video_id.is_empty()
                || recent.contains(&track.video_id)
                || !known.insert(track.video_id.clone())
            {
                continue;
            }
            // Artwork starts downloading only when its tile is visible.
            self.feed.push(track);
            added += 1;
        }

        // Related searches are the seeds for the next pages.
        let has_queries = !queries.is_empty();
        for q in queries {
            self.queue_feed_seed(&q);
        }
        // Song names also work as seeds, so the feed keeps going even when
        // YouTube sends no related searches.
        let names: Vec<String> = self
            .feed
            .iter()
            .rev()
            .take(8)
            .map(|t| format!("{} {}", t.display_title(), t.display_artists()))
            .collect();
        for name in names {
            self.queue_feed_seed(&name);
        }

        if added > 0 {
            self.feed_state = SearchState::Ready;
            save_feed_cache(&self.feed);
        } else if self.feed.is_empty() {
            self.feed_state = SearchState::Loading;
        }
        if added == 0 && !has_queries {
            // Empty or failed answer: wait a little before the next try.
            self.feed_backoff_until = Some(Instant::now() + Duration::from_millis(1500));
        }
        ctx.request_repaint();
    }

    /// Ask the server for lyrics of one track. The lookup uses public
    /// services (LRCLIB, then lyrics.ovh), so it needs no account or key.
    pub fn request_lyrics(&mut self, track: &Track) {
        if self.lyrics_for == track.video_id {
            return;
        }
        self.lyrics_for = track.video_id.clone();
        self.lyrics.clear();
        self.lyrics_source.clear();
        self.lyrics_synced = false;
        self.lyrics_last_active = -1;
        self.lyrics_state = SearchState::Loading;
        self.send_cmd(DaemonCommand::Lyrics {
            video_id: track.video_id.clone(),
            title: track.display_title().to_string(),
            artists: track.display_artists().to_string(),
            album: track.display_album().unwrap_or("").to_string(),
            duration_ms: track.duration_ms,
        });
    }

    pub fn toggle_lyrics(&mut self) {
        self.lyrics_open = !self.lyrics_open;
        if self.lyrics_open {
            if let Some(track) = self.current_track.clone() {
                self.request_lyrics(&track);
            }
        }
    }

    /// Read the configured music folder and turn the audio files into tracks.
    pub fn scan_local_folder(&mut self, ctx: &egui::Context) {
        let Some(folder) = self.config.music_folder.clone() else {
            self.local_tracks.clear();
            self.local_state = SearchState::Idle;
            return;
        };
        let root = PathBuf::from(&folder);
        if !root.is_dir() {
            self.local_tracks.clear();
            self.local_state = SearchState::Error;
            return;
        }
        self.local_state = SearchState::Loading;
        self.local_tracks = scan_audio_folder(&root, 400);
        self.local_state = if self.local_tracks.is_empty() {
            SearchState::Error
        } else {
            SearchState::Ready
        };
        for track in self.local_tracks.iter().take(8) {
            self.media.ensure_artwork(ctx, track);
        }
    }

    /// Native macOS folder chooser. Returns None when the user cancels.
    pub fn choose_music_folder(&mut self, ctx: &egui::Context) -> Option<String> {
        let output = std::process::Command::new("osascript")
            .arg("-e")
            .arg("POSIX path of (choose folder with prompt \"Choose your music folder\")")
            .output()
            .ok()?;
        if !output.status.success() {
            return None;
        }
        let path = String::from_utf8_lossy(&output.stdout).trim().to_string();
        if path.is_empty() {
            return None;
        }
        let path = path.trim_end_matches('/').to_string();
        self.config.music_folder = Some(path.clone());
        self.config.save();
        self.scan_local_folder(ctx);
        Some(path)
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
        // A feed request may be lost when the search box sends its own
        // suggest query. Free the slot after a few seconds so the feed moves on.
        if let Some((_, at)) = &self.feed_pending {
            if at.elapsed() > Duration::from_secs(6) {
                self.feed_pending = None;
            }
        }
        for event in self.daemon.poll_events() {
            match event {
                DaemonEvent::Ready { .. } => {
                    self.bridge_state = BridgeState::Online;
                    self.bridge_error.clear();
                    // Build the feed as soon as the engine can answer.
                    self.request_feed();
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
                    if self.lyrics_open || !self.show_home {
                        if let Some(t) = self.current_track.clone() {
                            self.request_lyrics(&t);
                        }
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
                    if self.is_feed_answer(&query) {
                        self.absorb_feed_answer(ctx, &query, queries, tracks);
                        continue;
                    }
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
                DaemonEvent::Discord {
                    enabled,
                    connected,
                    client_id,
                } => {
                    self.discord_enabled = enabled;
                    self.discord_connected = connected;
                    if !self.discord_id_dirty {
                        self.discord_id_edit = client_id.clone();
                    }
                    self.discord_client_id = client_id;
                }
                DaemonEvent::Lyrics {
                    video_id,
                    source,
                    synced,
                    lines,
                } => {
                    if video_id == self.lyrics_for {
                        self.lyrics_state = if lines.is_empty() {
                            SearchState::Error
                        } else {
                            SearchState::Ready
                        };
                        self.lyrics = lines;
                        self.lyrics_source = source;
                        self.lyrics_synced = synced;
                        self.lyrics_last_active = -1;
                    }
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
        // The server sends a snapshot 4 times a second. Write history only
        // when the song really changes, not on every tick.
        if self
            .recent_tracks
            .first()
            .map(|t| t.video_id == track.video_id)
            .unwrap_or(false)
        {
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
        // A play opens the full player page, so the home page is hidden.
        self.show_home = false;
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
        self.request_lyrics(&track);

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

    /// Original indices of the search results that pass the active filter.
    /// No track is cloned, so this is cheap enough to call each frame.
    pub fn filtered_indices(&self) -> Vec<usize> {
        self.search_results
            .iter()
            .enumerate()
            .filter(|(_, t)| {
                let is_cached = self.media.local_cache_for(&t.video_id).is_some();
                self.search_filter.matches(t, is_cached)
            })
            .map(|(idx, _)| idx)
            .collect()
    }

    pub fn filtered_len(&self) -> usize {
        self.search_results
            .iter()
            .filter(|t| {
                let is_cached = self.media.local_cache_for(&t.video_id).is_some();
                self.search_filter.matches(t, is_cached)
            })
            .count()
    }

    fn handle_keyboard(&mut self, ctx: &egui::Context) {
        let wants_text = ctx.wants_keyboard_input();

        if ctx.input(|i| i.key_pressed(egui::Key::Escape)) {
            if self.lyrics_open {
                self.lyrics_open = false;
                return;
            }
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
            if !self.show_home {
                self.show_home = true;
                return;
            }
        }

        // Cmd+L opens or closes the lyrics panel.
        if ctx.input(|i| i.modifiers.command && i.key_pressed(egui::Key::L)) {
            self.toggle_lyrics();
            return;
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

        // Single-key shortcuts: N next, P previous, M mute, H home/player.
        if !wants_text && !ctx.input(|i| i.modifiers.command) {
            if ctx.input(|i| i.key_pressed(egui::Key::N)) {
                self.send_cmd(DaemonCommand::Next);
                return;
            }
            if ctx.input(|i| i.key_pressed(egui::Key::P)) {
                self.send_cmd(DaemonCommand::Prev);
                return;
            }
            if ctx.input(|i| i.key_pressed(egui::Key::M)) {
                let next_vol = if self.volume == 0 {
                    self.unmuted_volume.max(25)
                } else {
                    self.unmuted_volume = self.volume;
                    0
                };
                self.volume = next_vol;
                self.send_cmd(DaemonCommand::Volume { volume: next_vol });
                return;
            }
            if ctx.input(|i| i.key_pressed(egui::Key::H)) {
                self.show_home = !self.show_home;
                return;
            }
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
            let filtered = self.filtered_indices();
            if !filtered.is_empty() {
                if ctx.input(|i| i.key_pressed(egui::Key::ArrowDown)) {
                    let pos = filtered
                        .iter()
                        .position(|idx| *idx == self.selected_index)
                        .unwrap_or(0);
                    let next = (pos + 1).min(filtered.len() - 1);
                    self.selected_index = filtered[next];
                    let selected_track = self.search_results[filtered[next]].clone();
                    self.media.ensure_metadata(ctx, &selected_track);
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
                        .position(|idx| *idx == self.selected_index)
                        .unwrap_or(0);
                    let prev = pos.saturating_sub(1);
                    self.selected_index = filtered[prev];
                    let selected_track = self.search_results[filtered[prev]].clone();
                    self.media.ensure_metadata(ctx, &selected_track);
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
        write_in_background(path, text);
    }
}

/// Write a small state file off the UI thread, so disk I/O never drops a
/// frame. Falls back to a direct write outside a Tokio runtime.
fn write_in_background(path: PathBuf, text: String) {
    if let Ok(handle) = tokio::runtime::Handle::try_current() {
        handle.spawn_blocking(move || {
            let _ = std::fs::write(path, text);
        });
    } else {
        let _ = std::fs::write(path, text);
    }
}

#[derive(serde::Serialize, serde::Deserialize)]
struct FeedCache {
    at: u64,
    tracks: Vec<Track>,
}

fn feed_path() -> Option<PathBuf> {
    crate::model::config_dir().map(|dir| dir.join("feed.json"))
}

/// The last feed is drawn at once on start, so the window never waits for the
/// network. It is refreshed in the background when it is older than 4 hours.
fn load_feed_cache() -> Vec<Track> {
    let Some(path) = feed_path() else {
        return Vec::new();
    };
    let Ok(text) = std::fs::read_to_string(path) else {
        return Vec::new();
    };
    serde_json::from_str::<FeedCache>(&text)
        .ok()
        .filter(|cache| cache.at > 0)
        .map(|cache| cache.tracks)
        .unwrap_or_default()
}

fn save_feed_cache(tracks: &[Track]) {
    let Some(path) = feed_path() else {
        return;
    };
    if let Some(dir) = path.parent() {
        let _ = std::fs::create_dir_all(dir);
    }
    let at = std::time::SystemTime::now()
        .duration_since(std::time::UNIX_EPOCH)
        .map(|d| d.as_secs())
        .unwrap_or(0);
    let cache = FeedCache {
        at,
        tracks: tracks.to_vec(),
    };
    if let Ok(text) = serde_json::to_string(&cache) {
        write_in_background(path, text);
    }
}

/// Walk the folder and collect audio files as playable tracks. The video id
/// carries a "file:" prefix, so the server plays the path from disk.
fn scan_audio_folder(root: &Path, max: usize) -> Vec<Track> {
    const AUDIO_EXT: [&str; 9] = [
        "mp3", "m4a", "aac", "flac", "wav", "aiff", "aif", "ogg", "opus",
    ];
    fn walk(dir: &Path, depth: usize, out: &mut Vec<(String, PathBuf)>, max: usize) {
        if depth > 4 || out.len() >= max {
            return;
        }
        let Ok(entries) = std::fs::read_dir(dir) else {
            return;
        };
        let mut items: Vec<_> = entries.flatten().collect();
        items.sort_by_key(|e| e.file_name());
        for entry in items {
            if out.len() >= max {
                return;
            }
            let path = entry.path();
            if path.is_dir() {
                walk(&path, depth + 1, out, max);
                continue;
            }
            let ext = path
                .extension()
                .map(|e| e.to_string_lossy().to_lowercase())
                .unwrap_or_default();
            if AUDIO_EXT.contains(&ext.as_str()) {
                let name = path
                    .file_name()
                    .map(|n| n.to_string_lossy().to_string())
                    .unwrap_or_default();
                out.push((name, path));
            }
        }
    }

    let mut files: Vec<(String, PathBuf)> = Vec::new();
    walk(root, 0, &mut files, max);
    files.sort_by(|a, b| a.0.to_lowercase().cmp(&b.0.to_lowercase()));
    files
        .into_iter()
        .map(|(name, path)| {
            let stem = name.rsplit_once('.').map(|(s, _)| s).unwrap_or(&name);
            let title = stem
                .split_once(" - ")
                .map(|(artist, song)| (song.trim().to_string(), artist.trim().to_string()))
                .unwrap_or_else(|| (stem.trim().to_string(), String::new()));
            Track {
                video_id: format!("file:{}", path.display()),
                title: Some(title.0),
                artists: if title.1.is_empty() {
                    Some("Local file".to_string())
                } else {
                    Some(title.1)
                },
                album: None,
                thumbnail_url: None,
                duration_ms: 0,
            }
        })
        .collect()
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
    use std::sync::atomic::{AtomicBool, AtomicUsize, Ordering};
    use std::sync::OnceLock;
    static FRAMES: AtomicUsize = AtomicUsize::new(0);
    static START: OnceLock<Instant> = OnceLock::new();
    static SHOT: AtomicBool = AtomicBool::new(false);
    if std::env::var_os("LITEMUSIC_SHOT").is_none() {
        return;
    }
    let n = FRAMES.fetch_add(1, Ordering::Relaxed);
    let start = START.get_or_init(Instant::now);
    // Wait a few seconds, so a network panel such as lyrics can fill in.
    let ready = n >= 3 && start.elapsed().as_millis() >= 9000;
    if ready && !SHOT.swap(true, Ordering::Relaxed) {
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

/// Old or small machines get the lean render path: no grain texture and a
/// slower equalizer clock. The painted backdrop and all controls stay the same.
fn detect_low_power() -> bool {
    let cores = std::thread::available_parallelism()
        .map(|n| n.get())
        .unwrap_or(2);
    let mem_gib = std::process::Command::new("sysctl")
        .args(["-n", "hw.memsize"])
        .output()
        .ok()
        .and_then(|o| String::from_utf8_lossy(&o.stdout).trim().parse::<u64>().ok())
        .map(|bytes| bytes / (1024 * 1024 * 1024))
        .unwrap_or(8);
    cores <= 4 || mem_gib < 8
}

impl eframe::App for LiteMusicApp {
    fn update(&mut self, ctx: &egui::Context, _frame: &mut eframe::Frame) {
        debug_screenshot(ctx);
        // Re-apply egui style only when theme or density changes
        let desired = (self.config.theme, self.config.compact_density);
        if self.last_applied_theme != Some(desired) {
            ThemeTokens::for_id(self.config.theme)
                .apply_to_egui(ctx, self.config.compact_density);
            self.last_applied_theme = Some(desired);
        }

        // Start a smooth cross-fade when the selected palette changes.
        if self.theme_target != self.config.theme {
            self.theme_from = self.theme();
            self.theme_to = ThemeTokens::for_id(self.config.theme);
            self.theme_target = self.config.theme;
            self.theme_blend = 0.0;
        }
        if self.theme_blend < 1.0 {
            let dt = ctx.input(|i| i.stable_dt).clamp(0.001, 0.05);
            self.theme_blend = (self.theme_blend + dt / 0.30).min(1.0);
            ctx.request_repaint();
        }

        // Sleep timer pauses the music when it runs out.
        if let Some(until) = self.sleep_until {
            let now = Instant::now();
            if now >= until {
                self.sleep_until = None;
                self.sleep_minutes = 0;
                if matches!(
                    self.status,
                    PlaybackStatus::Playing | PlaybackStatus::Loading
                ) {
                    self.send_cmd(DaemonCommand::Toggle);
                }
                self.toast(ToastKind::Info, "Sleep timer ended. Music paused.".to_string());
            } else {
                ctx.request_repaint_after(until - now);
            }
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
            self.low_power,
        );

        let theme = self.theme();
        let active_tint = if self.config.dynamic_artwork_tint {
            Some(self.motion.current_tint(theme.bg_ambient))
        } else {
            None
        };

        // In full screen there is no desktop to blur, so the app paints its
        // own opaque glass colour instead of showing black. The blur also
        // turns off there: it would only sample black.
        let fullscreen = ctx.input(|i| i.viewport().fullscreen.unwrap_or(false));
        let blur_now = self.glass_installed
            && self.blur_allowed
            && (self.config.window_blur || self.blur_env)
            && !fullscreen;
        if fullscreen != self.fullscreen || blur_now != self.native_glass {
            self.fullscreen = fullscreen;
            if blur_now != self.native_glass {
                crate::macos::set_window_blur(blur_now);
                self.native_glass = blur_now;
            }
        }

        // Paint atmospheric liquid-glass backdrop across entire viewport
        let screen_rect = ctx.screen_rect();
        let bg_painter = ctx.layer_painter(egui::LayerId::background());
        if fullscreen {
            bg_painter.rect_filled(screen_rect, egui::Rounding::ZERO, theme.bg_bottom);
        }
        paint_backdrop(
            &bg_painter,
            screen_rect,
            &theme,
            self.grain.as_ref(),
            active_tint,
            self.native_glass && !fullscreen,
        );

        // Chrome & panels
        views::top_bar::render(self, ctx, &theme);
        views::player_bar::render(self, ctx, &theme);
        views::queue::render(self, ctx, &theme);
        views::stage::render(self, ctx, &theme);
        views::overlays::render_dsp_window(self, ctx, &theme);
        views::overlays::render_lyrics_window(self, ctx, &theme);
        views::overlays::render_prefs_window(self, ctx, &theme);
        views::overlays::render_toasts(self, ctx, &theme);

        // No idle repaint: the glass is costly, so draw only on input or animation.
        // Screenshot mode keeps a slow frame clock, so a late panel is captured.
        if std::env::var_os("LITEMUSIC_SHOT").is_some() {
            ctx.request_repaint_after(std::time::Duration::from_millis(250));
        }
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
