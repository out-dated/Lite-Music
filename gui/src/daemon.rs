//! Client for the local `litemusic-daemon` C server on 127.0.0.1:52023.
//!
//! The server owns search, metadata, stream resolving and playback. The GUI
//! sends one JSON command per line and reads one JSON event per line. The
//! server starts on demand, so the app still opens with one click.

use std::collections::VecDeque;
use std::io::{BufRead, BufReader, Write};
use std::net::TcpStream;
use std::path::PathBuf;
use std::process::{Child, Command, Stdio};
use std::sync::mpsc;
use std::sync::{Arc, Mutex};
use std::thread;
use std::time::Duration;

use anyhow::{Context, Result};
use eframe::egui;
use serde::{Deserialize, Serialize};

use crate::model::{LyricLine, Track};

#[derive(Debug, Clone, Serialize, Deserialize)]
#[serde(tag = "cmd", rename_all = "snake_case")]
pub enum DaemonCommand {
    Search {
        id: i64,
        query: String,
    },
    Suggest {
        query: String,
    },
    Play {
        id: i64,
        video_id: String,
        track: Track,
        #[serde(default)]
        start_ms: i64,
        #[serde(default)]
        paused: bool,
    },
    PlayIndex {
        index: usize,
    },
    Download {
        video_id: String,
    },
    Lyrics {
        video_id: String,
        title: String,
        artists: String,
        album: String,
        duration_ms: i64,
    },
    Prefetch {
        video_id: String,
    },
    Toggle,
    Stop,
    Next,
    Prev,
    Seek {
        position_ms: i64,
    },
    Volume {
        volume: i32,
    },
    Dsp {
        bass_db: Option<f64>,
        gain_db: Option<f64>,
        normalize: Option<bool>,
        speed: Option<f64>,
        pitch_semitones: Option<i32>,
    },
    Discord {
        enabled: bool,
        client_id: String,
    },
    State,
    Quit,
}

#[derive(Debug, Clone, Serialize, Deserialize)]
#[serde(tag = "event", rename_all = "snake_case")]
pub enum DaemonEvent {
    Ready {
        protocol: i32,
    },
    Snapshot {
        status: String,
        position_ms: i64,
        duration_ms: i64,
        volume: i32,
        index: usize,
        queue_count: usize,
        error: String,
        track: Option<Track>,
    },
    Queue {
        tracks: Vec<Track>,
        count: usize,
        index: usize,
    },
    TrackList {
        id: Option<i64>,
        query: String,
        tracks: Vec<Track>,
    },
    Suggest {
        query: String,
        queries: Vec<String>,
        tracks: Vec<Track>,
    },
    Dsp {
        bass_db: f64,
        gain_db: f64,
        normalize: i32,
        speed: f64,
        pitch_semitones: i32,
    },
    Discord {
        enabled: bool,
        connected: bool,
        client_id: String,
    },
    Lyrics {
        video_id: String,
        source: String,
        synced: bool,
        lines: Vec<LyricLine>,
    },
    Status {
        message: String,
    },
    Error {
        id: Option<i64>,
        code: String,
        message: String,
        video_id: Option<String>,
    },
    #[serde(skip)]
    Disconnected,
}

pub const SERVER_ADDR: &str = "127.0.0.1:52023";

pub struct DaemonClient {
    process: Arc<Mutex<Option<Child>>>,
    sender: Arc<Mutex<Option<mpsc::Sender<DaemonCommand>>>>,
    events: Arc<Mutex<VecDeque<DaemonEvent>>>,
    search_id: Mutex<i64>,
    daemon_path: Option<PathBuf>,
}

impl DaemonClient {
    pub fn new() -> Self {
        let daemon_path = discover_daemon_binary();
        Self {
            process: Arc::new(Mutex::new(None)),
            sender: Arc::new(Mutex::new(None)),
            events: Arc::new(Mutex::new(VecDeque::new())),
            search_id: Mutex::new(0),
            daemon_path,
        }
    }

    pub fn daemon_path_display(&self) -> String {
        self.daemon_path
            .as_ref()
            .map(|p| p.display().to_string())
            .unwrap_or_else(|| "litemusic-server (not found)".to_string())
    }

    /// Connect to the server, or start it first. Never blocks the first frame:
    /// a worker thread retries the connection while the window opens.
    pub fn start(&self, ctx: egui::Context) -> Result<()> {
        let (tx, rx) = mpsc::channel::<DaemonCommand>();
        *self.sender.lock().unwrap() = Some(tx);

        let events = self.events.clone();
        let process = self.process.clone();
        let daemon_path = self.daemon_path.clone();

        thread::spawn(move || {
            // A server may already be running (manual start or fast relaunch).
            let mut stream = connect_retry(20, 60); /* about 1.2 s */
            if stream.is_none() {
                if let Some(path) = daemon_path {
                    match Command::new(&path)
                        .stdin(Stdio::null())
                        .stdout(Stdio::null())
                        .stderr(Stdio::null())
                        .spawn()
                    {
                        Ok(child) => {
                            *process.lock().unwrap() = Some(child);
                        }
                        Err(err) => {
                            eprintln!("[gui] cannot start server at {}: {err}", path.display());
                        }
                    }
                }
                stream = connect_retry(200, 50); /* up to 10 s */
            }

            let Some(stream) = stream else {
                let mut q = events.lock().unwrap();
                q.push_back(DaemonEvent::Status {
                    message: format!("Cannot reach the server on {SERVER_ADDR}"),
                });
                q.push_back(DaemonEvent::Disconnected);
                ctx.request_repaint();
                return;
            };
            let _ = stream.set_nodelay(true);
            let Ok(mut writer) = stream.try_clone() else {
                let mut q = events.lock().unwrap();
                q.push_back(DaemonEvent::Disconnected);
                ctx.request_repaint();
                return;
            };

            // Commands: one JSON line each, in order.
            thread::spawn(move || {
                for cmd in rx {
                    let Ok(json) = serde_json::to_string(&cmd) else {
                        continue;
                    };
                    if writer.write_all(json.as_bytes()).is_err()
                        || writer.write_all(b"\n").is_err()
                        || writer.flush().is_err()
                    {
                        break;
                    }
                }
            });

            // Events: one JSON line each from the server.
            let reader = BufReader::new(stream);
            for line in reader.lines().flatten() {
                let trimmed = line.trim();
                if trimmed.is_empty() {
                    continue;
                }
                match serde_json::from_str::<DaemonEvent>(trimmed) {
                    Ok(event) => {
                        let mut q = events.lock().unwrap();
                        q.push_back(event);
                        if q.len() > 1000 {
                            q.pop_front();
                        }
                        ctx.request_repaint();
                    }
                    Err(err) => {
                        eprintln!("[gui] server json parse warning: {err} :: {trimmed}");
                    }
                }
            }
            let mut q = events.lock().unwrap();
            q.push_back(DaemonEvent::Disconnected);
            ctx.request_repaint();
        });

        self.send(DaemonCommand::State)?;
        Ok(())
    }

    pub fn send(&self, cmd: DaemonCommand) -> Result<()> {
        if let Some(tx) = self.sender.lock().unwrap().as_ref() {
            tx.send(cmd).context("server command channel closed")?;
            Ok(())
        } else {
            anyhow::bail!("server is not running")
        }
    }

    pub fn poll_events(&self) -> Vec<DaemonEvent> {
        let mut events = self.events.lock().unwrap();
        events.drain(..).collect()
    }

    pub fn next_search_id(&self) -> i64 {
        let mut id = self.search_id.lock().unwrap();
        *id += 1;
        *id
    }

    pub fn shutdown(&self) {
        let _ = self.send(DaemonCommand::Quit);
        // Close the channel so the writer thread flushes Quit and exits.
        *self.sender.lock().unwrap() = None;
        if let Some(mut child) = self.process.lock().unwrap().take() {
            for _ in 0..60 {
                match child.try_wait() {
                    Ok(Some(_)) => return,
                    Ok(None) => thread::sleep(Duration::from_millis(25)),
                    Err(_) => break,
                }
            }
            let _ = child.kill();
            let _ = child.wait();
        }
    }
}

/// Try `max_attempts` times, `delay_ms` apart, to reach the local server.
fn connect_retry(max_attempts: u32, delay_ms: u64) -> Option<TcpStream> {
    for attempt in 0..max_attempts {
        if let Ok(stream) = TcpStream::connect(SERVER_ADDR) {
            return Some(stream);
        }
        if attempt + 1 < max_attempts {
            thread::sleep(Duration::from_millis(delay_ms));
        }
    }
    None
}

/// Locate `litemusic-server` across app-bundle, workspace build, and PATH
/// locations. The older `litemusic-daemon` name still works.
fn discover_daemon_binary() -> Option<PathBuf> {
    const NAMES: [&str; 2] = ["litemusic-server", "litemusic-daemon"];
    let mut roots = Vec::new();

    if let Ok(exe) = std::env::current_exe() {
        if let Some(dir) = exe.parent() {
            roots.push(dir.to_path_buf());
            roots.push(dir.join(".."));
            roots.push(dir.join("../.."));
            roots.push(dir.join("../../.."));
            roots.push(dir.join("../../../.."));
        }
    }
    if let Ok(cwd) = std::env::current_dir() {
        roots.push(cwd.clone());
        if let Some(parent) = cwd.parent() {
            roots.push(parent.to_path_buf());
        }
    }

    for name in NAMES {
        for root in &roots {
            let candidates = [
                root.join(name),
                root.join("build").join(name),
                root.join("LiteMusic.app/Contents/MacOS").join(name),
            ];
            for path in candidates {
                if path.is_file() {
                    return Some(path);
                }
            }
        }
        if let Ok(path_var) = std::env::var("PATH") {
            for dir in std::env::split_paths(&path_var) {
                let candidate = dir.join(name);
                if candidate.is_file() {
                    return Some(candidate);
                }
            }
        }
    }

    None
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn parses_daemon_snapshot_and_track_list() {
        let snap = r#"{"event":"snapshot","status":"playing","position_ms":1200,"duration_ms":213000,"volume":75,"index":0,"queue_count":10,"error":"","track":{"video_id":"abc123","title":"Test Song","artists":"Artist","album":"Album","thumbnail_url":"https://example.com/a.jpg","duration_ms":213000}}"#;
        let ev: DaemonEvent = serde_json::from_str(snap).expect("snapshot should parse");
        match ev {
            DaemonEvent::Snapshot { status, volume, track, .. } => {
                assert_eq!(status, "playing");
                assert_eq!(volume, 75);
                assert_eq!(track.unwrap().video_id, "abc123");
            }
            _ => panic!("unexpected event variant"),
        }

        let cmd = DaemonCommand::Search {
            id: 42,
            query: "daft punk".to_string(),
        };
        let serialized = serde_json::to_string(&cmd).expect("command should serialize");
        assert!(serialized.contains(r#""cmd":"search""#));
        assert!(serialized.contains(r#""id":42"#));
    }
}
