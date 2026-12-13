//! Process bridge communicating with the `litemusic-daemon` C backend via JSON lines.

use std::collections::VecDeque;
use std::io::{BufRead, BufReader, Write};
use std::path::PathBuf;
use std::process::{Child, Command, Stdio};
use std::sync::{Arc, Mutex};
use std::thread;

use anyhow::{Context, Result};
use eframe::egui;
use serde::{Deserialize, Serialize};

use crate::model::Track;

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

pub struct DaemonClient {
    process: Mutex<Option<Child>>,
    sender: Mutex<Option<tokio::sync::mpsc::UnboundedSender<DaemonCommand>>>,
    events: Arc<Mutex<VecDeque<DaemonEvent>>>,
    search_id: Mutex<i64>,
    daemon_path: Option<PathBuf>,
}

impl DaemonClient {
    pub fn new() -> Self {
        let daemon_path = discover_daemon_binary();
        Self {
            process: Mutex::new(None),
            sender: Mutex::new(None),
            events: Arc::new(Mutex::new(VecDeque::new())),
            search_id: Mutex::new(0),
            daemon_path,
        }
    }

    pub fn daemon_path_display(&self) -> String {
        self.daemon_path
            .as_ref()
            .map(|p| p.display().to_string())
            .unwrap_or_else(|| "litemusic-daemon (not found)".to_string())
    }

    pub fn start(&self, ctx: egui::Context) -> Result<()> {
        let daemon_path = self
            .daemon_path
            .clone()
            .context("could not locate litemusic-daemon executable")?;

        let mut child = Command::new(&daemon_path)
            .stdin(Stdio::piped())
            .stdout(Stdio::piped())
            .stderr(Stdio::piped())
            .spawn()
            .with_context(|| format!("failed to start daemon at {}", daemon_path.display()))?;

        let stdin = child.stdin.take().context("daemon has no stdin pipe")?;
        let stdout = child.stdout.take().context("daemon has no stdout pipe")?;
        let stderr = child.stderr.take().context("daemon has no stderr pipe")?;

        *self.process.lock().unwrap() = Some(child);

        let (tx, mut rx) = tokio::sync::mpsc::unbounded_channel::<DaemonCommand>();
        *self.sender.lock().unwrap() = Some(tx);

        let mut stdin = stdin;
        tokio::spawn(async move {
            while let Some(cmd) = rx.recv().await {
                let Ok(json) = serde_json::to_string(&cmd) else {
                    continue;
                };
                if stdin.write_all(json.as_bytes()).is_err() {
                    break;
                }
                if stdin.write_all(b"\n").is_err() {
                    break;
                }
                if stdin.flush().is_err() {
                    break;
                }
            }
        });

        let events = self.events.clone();
        thread::spawn(move || {
            let reader = BufReader::new(stdout);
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
                        eprintln!("[gui] daemon json parse warning: {err} :: {trimmed}");
                    }
                }
            }
            let mut q = events.lock().unwrap();
            q.push_back(DaemonEvent::Disconnected);
            ctx.request_repaint();
        });

        thread::spawn(move || {
            let reader = BufReader::new(stderr);
            for line in reader.lines().flatten() {
                eprintln!("[daemon] {line}");
            }
        });

        self.send(DaemonCommand::State)?;
        Ok(())
    }

    pub fn send(&self, cmd: DaemonCommand) -> Result<()> {
        if let Some(tx) = self.sender.lock().unwrap().as_ref() {
            tx.send(cmd).context("daemon command channel closed")?;
            Ok(())
        } else {
            anyhow::bail!("daemon is not running")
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
        if let Some(mut child) = self.process.lock().unwrap().take() {
            let _ = child.wait();
        }
    }
}

/// Locate `litemusic-daemon` across app-bundle, workspace build, and PATH locations.
fn discover_daemon_binary() -> Option<PathBuf> {
    let mut candidates = Vec::new();

    if let Ok(exe) = std::env::current_exe() {
        if let Some(dir) = exe.parent() {
            candidates.push(dir.join("litemusic-daemon"));
            candidates.push(dir.join("../../../build/litemusic-daemon"));
            candidates.push(dir.join("../../build/litemusic-daemon"));
            candidates.push(dir.join("../build/litemusic-daemon"));
            candidates.push(dir.join("../../../LiteMusic.app/Contents/MacOS/litemusic-daemon"));
        }
    }

    if let Ok(cwd) = std::env::current_dir() {
        candidates.push(cwd.join("build/litemusic-daemon"));
        candidates.push(cwd.join("../build/litemusic-daemon"));
        candidates.push(cwd.join("LiteMusic.app/Contents/MacOS/litemusic-daemon"));
        candidates.push(cwd.join("../LiteMusic.app/Contents/MacOS/litemusic-daemon"));
    }

    for path in candidates {
        if path.is_file() {
            return Some(path);
        }
    }

    // Fallback to PATH lookup
    if let Ok(path_var) = std::env::var("PATH") {
        for dir in std::env::split_paths(&path_var) {
            let candidate = dir.join("litemusic-daemon");
            if candidate.is_file() {
                return Some(candidate);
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
