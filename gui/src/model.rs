//! Domain data types, playback models, and local audio cache inspection.

use serde::{Deserialize, Serialize};
use std::path::PathBuf;
use std::time::Instant;

use crate::daemon::DaemonCommand;

/// A playable music track returned by InnerTube search, suggestions, or watch queue.
#[derive(Debug, Clone, Serialize, Deserialize, PartialEq)]
pub struct Track {
    pub video_id: String,
    pub title: Option<String>,
    pub artists: Option<String>,
    pub album: Option<String>,
    pub thumbnail_url: Option<String>,
    pub duration_ms: i64,
}

impl Track {
    pub fn display_title(&self) -> &str {
        self.title
            .as_deref()
            .filter(|s| !s.trim().is_empty())
            .unwrap_or("Unknown track")
    }

    pub fn display_artists(&self) -> &str {
        self.artists
            .as_deref()
            .filter(|s| !s.trim().is_empty())
            .unwrap_or("Unknown artist")
    }

    pub fn display_album(&self) -> Option<&str> {
        self.album.as_deref().filter(|s| !s.trim().is_empty())
    }

    pub fn duration_str(&self) -> String {
        format_time_ms(self.duration_ms)
    }

    /// Upgrade small Google/YouTube Music thumbnail dimensions (e.g. w60-h60 or w120-h120)
    /// to sharper 360x360 artwork suitable for retina cards and hero previews.
    pub fn best_thumbnail_url(&self) -> Option<String> {
        let raw = self.thumbnail_url.as_deref()?.trim();
        if raw.is_empty() {
            return None;
        }
        let upgraded = raw
            .replace("=w60-h60-", "=w360-h360-")
            .replace("=w120-h120-", "=w360-h360-")
            .replace("=w226-h226-", "=w360-h360-");
        Some(upgraded)
    }

    /// Inspect `~/.cache/litemusic/audio/` for a previously downloaded audio file.
    pub fn local_cache_info(&self) -> Option<LocalCacheInfo> {
        let cache_dir = audio_cache_dir()?;
        let entries = std::fs::read_dir(cache_dir).ok()?;
        let prefix = format!("{}.", self.video_id);
        for entry in entries.flatten() {
            let name = entry.file_name();
            let name_str = name.to_string_lossy();
            if name_str.starts_with(&prefix) {
                let meta = entry.metadata().ok()?;
                let ext = name_str
                    .rsplit('.')
                    .next()
                    .unwrap_or("audio")
                    .to_uppercase();
                return Some(LocalCacheInfo {
                    ext,
                    bytes: meta.len(),
                });
            }
        }
        None
    }
}

/// One lyric line from a public lyrics service. `t` is the start time in ms,
/// or -1 when the service has no timestamps.
#[derive(Debug, Clone, Serialize, Deserialize, PartialEq)]
pub struct LyricLine {
    pub t: i64,
    pub text: String,
}

#[derive(Debug, Clone)]
pub struct LocalCacheInfo {
    pub ext: String,
    pub bytes: u64,
}

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum PlaybackStatus {
    Idle,
    Loading,
    Playing,
    Paused,
    Stopped,
    Error,
}

impl From<&str> for PlaybackStatus {
    fn from(s: &str) -> Self {
        match s {
            "playing" => PlaybackStatus::Playing,
            "paused" => PlaybackStatus::Paused,
            "loading" => PlaybackStatus::Loading,
            "stopped" => PlaybackStatus::Stopped,
            "error" => PlaybackStatus::Error,
            _ => PlaybackStatus::Idle,
        }
    }
}

#[derive(Debug, Clone)]
pub struct SuggestData {
    pub query: String,
    pub queries: Vec<String>,
    pub tracks: Vec<Track>,
}

#[derive(Debug, Clone, PartialEq)]
pub struct DspSettings {
    pub bass_db: f64,
    pub gain_db: f64,
    pub normalize: bool,
    pub speed: f64,
    pub pitch_semitones: i32,
}

impl Default for DspSettings {
    fn default() -> Self {
        Self {
            bass_db: 0.0,
            gain_db: 0.0,
            normalize: false,
            speed: 1.0,
            pitch_semitones: 0,
        }
    }
}

impl DspSettings {
    pub fn to_command(&self) -> DaemonCommand {
        DaemonCommand::Dsp {
            bass_db: Some(self.bass_db),
            gain_db: Some(self.gain_db),
            normalize: Some(self.normalize),
            speed: Some(self.speed),
            pitch_semitones: Some(self.pitch_semitones),
        }
    }

    pub fn is_neutral(&self) -> bool {
        self.bass_db.abs() < 0.05
            && self.gain_db.abs() < 0.05
            && !self.normalize
            && (self.speed - 1.0).abs() < 0.01
            && self.pitch_semitones == 0
    }

    pub fn active_tags(&self) -> Vec<String> {
        let mut tags = Vec::new();
        if self.bass_db.abs() >= 0.05 {
            tags.push(format!("Bass {:+.1} dB", self.bass_db));
        }
        if self.gain_db.abs() >= 0.05 {
            tags.push(format!("Gain {:+.1} dB", self.gain_db));
        }
        if self.normalize {
            tags.push("R128 Norm".to_string());
        }
        if (self.speed - 1.0).abs() >= 0.01 {
            tags.push(format!("{:.2}×", self.speed));
        }
        if self.pitch_semitones != 0 {
            tags.push(format!("{:+} st", self.pitch_semitones));
        }
        tags
    }

    pub fn presets() -> [(&'static str, DspSettings); 4] {
        [
            ("Neutral", DspSettings::default()),
            (
                "Bass Boost",
                DspSettings {
                    bass_db: 6.0,
                    gain_db: -2.0,
                    normalize: false,
                    speed: 1.0,
                    pitch_semitones: 0,
                },
            ),
            (
                "Vocal Focus",
                DspSettings {
                    bass_db: -3.0,
                    gain_db: 2.0,
                    normalize: false,
                    speed: 1.0,
                    pitch_semitones: 0,
                },
            ),
            (
                "Normalized",
                DspSettings {
                    bass_db: 0.0,
                    gain_db: -1.0,
                    normalize: true,
                    speed: 1.0,
                    pitch_semitones: 0,
                },
            ),
        ]
    }
}

/// Asynchronously enriched metadata fetched for tracks (oEmbed + local cache status).
#[derive(Debug, Clone)]
pub struct EnrichedMeta {
    pub video_id: String,
    pub author_name: Option<String>,
    pub source_label: String,
    pub local_cache: Option<LocalCacheInfo>,
}

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum SearchFilter {
    All,
    WithAlbum,
    ShortUnder4m,
    Long4mPlus,
    CachedOnly,
}

impl SearchFilter {
    pub const ALL: [SearchFilter; 5] = [
        SearchFilter::All,
        SearchFilter::WithAlbum,
        SearchFilter::ShortUnder4m,
        SearchFilter::Long4mPlus,
        SearchFilter::CachedOnly,
    ];

    pub fn label(self) -> &'static str {
        match self {
            SearchFilter::All => "All",
            SearchFilter::WithAlbum => "Album Tagged",
            SearchFilter::ShortUnder4m => "< 4 min",
            SearchFilter::Long4mPlus => "4 min+",
            SearchFilter::CachedOnly => "Cached",
        }
    }

    pub fn matches(self, track: &Track, is_cached: bool) -> bool {
        match self {
            SearchFilter::All => true,
            SearchFilter::WithAlbum => track.display_album().is_some(),
            SearchFilter::ShortUnder4m => track.duration_ms > 0 && track.duration_ms < 240_000,
            SearchFilter::Long4mPlus => track.duration_ms >= 240_000,
            SearchFilter::CachedOnly => is_cached,
        }
    }
}

#[derive(Debug, Clone)]
pub struct Toast {
    pub kind: ToastKind,
    pub message: String,
    pub created: Instant,
}

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum ToastKind {
    Info,
    Success,
    Error,
}

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum SearchState {
    Idle,
    Loading,
    Ready,
    Error,
}

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum BridgeState {
    Starting,
    Online,
    Offline,
    Error,
}

pub fn format_time_ms(ms: i64) -> String {
    if ms <= 0 {
        return "0:00".to_string();
    }
    let total = ms / 1000;
    let m = total / 60;
    let s = total % 60;
    if m >= 60 {
        let h = m / 60;
        let m = m % 60;
        format!("{}:{:02}:{:02}", h, m, s)
    } else {
        format!("{}:{:02}", m, s)
    }
}

pub fn total_duration_ms(tracks: &[Track]) -> i64 {
    tracks.iter().map(|t| t.duration_ms.max(0)).sum()
}

pub fn home_dir() -> Option<PathBuf> {
    std::env::var_os("HOME").map(PathBuf::from)
}

pub fn config_dir() -> Option<PathBuf> {
    if let Some(xdg) = std::env::var_os("XDG_CONFIG_HOME") {
        if !xdg.is_empty() {
            return Some(PathBuf::from(xdg).join("litemusic"));
        }
    }
    home_dir().map(|h| h.join(".config").join("litemusic"))
}

pub fn audio_cache_dir() -> Option<PathBuf> {
    if let Some(xdg) = std::env::var_os("XDG_CACHE_HOME") {
        if !xdg.is_empty() {
            return Some(PathBuf::from(xdg).join("litemusic").join("audio"));
        }
    }
    home_dir().map(|h| h.join(".cache").join("litemusic").join("audio"))
}

pub fn thumb_cache_dir() -> Option<PathBuf> {
    if let Some(xdg) = std::env::var_os("XDG_CACHE_HOME") {
        if !xdg.is_empty() {
            return Some(PathBuf::from(xdg).join("litemusic").join("thumbs"));
        }
    }
    home_dir().map(|h| h.join(".cache").join("litemusic").join("thumbs"))
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn track_thumbnail_upgrade_and_formatting() {
        let track = Track {
            video_id: "dQw4w9WgXcQ".to_string(),
            title: Some("Never Gonna Give You Up".to_string()),
            artists: Some("Rick Astley".to_string()),
            album: Some("Whenever You Need Somebody".to_string()),
            thumbnail_url: Some(
                "https://yt3.googleusercontent.com/abc=w120-h120-l90-rj".to_string(),
            ),
            duration_ms: 213_000,
        };
        assert_eq!(track.duration_str(), "3:33");
        assert_eq!(
            track.best_thumbnail_url().as_deref(),
            Some("https://yt3.googleusercontent.com/abc=w360-h360-l90-rj")
        );
        assert!(SearchFilter::WithAlbum.matches(&track, false));
        assert!(SearchFilter::ShortUnder4m.matches(&track, false));
        assert!(!SearchFilter::Long4mPlus.matches(&track, false));
        assert!(!SearchFilter::CachedOnly.matches(&track, false));
        assert!(SearchFilter::CachedOnly.matches(&track, true));
    }
}
