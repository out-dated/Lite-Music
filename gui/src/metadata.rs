//! Asynchronous artwork downloader, image decoder, palette extractor, and metadata enricher.
//! Runs all network I/O and image decoding on Tokio worker tasks so the UI stays at full frame rate.

use std::collections::{HashMap, HashSet, VecDeque};
use std::sync::Arc;

use eframe::egui::{self, Color32, Rect, Rounding, Stroke};
use serde::Deserialize;
use tokio::process::Command;
use tokio::sync::{mpsc, Semaphore};

use crate::glass::{paint_icon, IconKind};
use crate::model::{audio_cache_dir, thumb_cache_dir, EnrichedMeta, LocalCacheInfo, Track};
use crate::theme::{with_alpha, ThemeTokens};

const MAX_CACHED_TEXTURES: usize = 96;
/// Artwork larger than this is scaled down on decode. 360 px covers the
/// hero cover at this window size and keeps GPU memory small.
const MAX_ART_SIDE: u32 = 384;

pub struct ArtworkEntry {
    pub texture: egui::TextureHandle,
    pub accent_color: Option<Color32>,
}

struct DecodedArtwork {
    video_id: String,
    width: usize,
    height: usize,
    rgba: Vec<u8>,
    accent_color: Option<Color32>,
}

enum FetchOutcome {
    Artwork(DecodedArtwork),
    ArtworkFailed(String),
    Metadata(EnrichedMeta),
    LocalCacheIndex(HashMap<String, LocalCacheInfo>),
}

#[derive(Deserialize)]
struct OEmbedPayload {
    author_name: Option<String>,
    provider_name: Option<String>,
}

pub struct MediaFetcher {
    artworks: HashMap<String, ArtworkEntry>,
    lru_order: VecDeque<String>,
    in_flight_art: HashSet<String>,
    failed_art: HashSet<String>,

    metadata: HashMap<String, EnrichedMeta>,
    in_flight_meta: HashSet<String>,
    local_audio_index: HashMap<String, LocalCacheInfo>,

    tx: mpsc::UnboundedSender<FetchOutcome>,
    rx: mpsc::UnboundedReceiver<FetchOutcome>,
    art_semaphore: Arc<Semaphore>,
    meta_semaphore: Arc<Semaphore>,
}

impl MediaFetcher {
    pub fn new() -> Self {
        let (tx, rx) = mpsc::unbounded_channel();
        let tx_index = tx.clone();
        tokio::spawn(async move {
            let index = tokio::task::spawn_blocking(scan_local_audio_cache)
                .await
                .unwrap_or_default();
            let _ = tx_index.send(FetchOutcome::LocalCacheIndex(index));
        });

        Self {
            artworks: HashMap::new(),
            lru_order: VecDeque::new(),
            in_flight_art: HashSet::new(),
            failed_art: HashSet::new(),
            metadata: HashMap::new(),
            in_flight_meta: HashSet::new(),
            local_audio_index: HashMap::new(),
            tx,
            rx,
            art_semaphore: Arc::new(Semaphore::new(6)),
            meta_semaphore: Arc::new(Semaphore::new(3)),
        }
    }

    /// Drain completed async artwork & metadata results and upload textures to GPU.
    pub fn poll(&mut self, ctx: &egui::Context) {
        while let Ok(outcome) = self.rx.try_recv() {
            match outcome {
                FetchOutcome::Artwork(decoded) => {
                    self.in_flight_art.remove(&decoded.video_id);
                    let image = egui::ColorImage::from_rgba_unmultiplied(
                        [decoded.width, decoded.height],
                        &decoded.rgba,
                    );
                    let texture = ctx.load_texture(
                        format!("thumb_{}", decoded.video_id),
                        image,
                        egui::TextureOptions::LINEAR,
                    );
                    self.insert_artwork(
                        decoded.video_id,
                        ArtworkEntry {
                            texture,
                            accent_color: decoded.accent_color,
                        },
                    );
                }
                FetchOutcome::ArtworkFailed(video_id) => {
                    self.in_flight_art.remove(&video_id);
                    self.failed_art.insert(video_id);
                }
                FetchOutcome::Metadata(meta) => {
                    self.in_flight_meta.remove(&meta.video_id);
                    if let Some(ref cache) = meta.local_cache {
                        self.local_audio_index
                            .insert(meta.video_id.clone(), cache.clone());
                    }
                    self.metadata.insert(meta.video_id.clone(), meta);
                }
                FetchOutcome::LocalCacheIndex(index) => {
                    self.local_audio_index = index;
                }
            }
        }
    }

    fn insert_artwork(&mut self, video_id: String, entry: ArtworkEntry) {
        if !self.artworks.contains_key(&video_id) {
            self.lru_order.push_back(video_id.clone());
        }
        self.artworks.insert(video_id, entry);
        while self.artworks.len() > MAX_CACHED_TEXTURES {
            if let Some(oldest) = self.lru_order.pop_front() {
                self.artworks.remove(&oldest);
            } else {
                break;
            }
        }
    }

    pub fn get_artwork(&self, video_id: &str) -> Option<&ArtworkEntry> {
        self.artworks.get(video_id)
    }

    pub fn get_metadata(&self, video_id: &str) -> Option<&EnrichedMeta> {
        self.metadata.get(video_id)
    }

    pub fn local_cache_for(&self, video_id: &str) -> Option<&LocalCacheInfo> {
        self.local_audio_index.get(video_id)
    }

    pub fn ensure_artwork(&mut self, ctx: &egui::Context, track: &Track) {
        if track.video_id.is_empty()
            || self.artworks.contains_key(&track.video_id)
            || self.in_flight_art.contains(&track.video_id)
            || self.failed_art.contains(&track.video_id)
        {
            return;
        }
        let Some(url) = track.best_thumbnail_url() else {
            return;
        };

        self.in_flight_art.insert(track.video_id.clone());
        let fallback_url = track.thumbnail_url.clone().unwrap_or_else(|| url.clone());
        let video_id = track.video_id.clone();
        let tx = self.tx.clone();
        let sem = self.art_semaphore.clone();
        let ctx = ctx.clone();

        tokio::spawn(async move {
            let Ok(_permit) = sem.acquire().await else {
                return;
            };
            let result = fetch_and_decode_artwork(&video_id, &url, &fallback_url).await;
            match result {
                Some(decoded) => {
                    let _ = tx.send(FetchOutcome::Artwork(decoded));
                }
                None => {
                    let _ = tx.send(FetchOutcome::ArtworkFailed(video_id));
                }
            }
            ctx.request_repaint();
        });
    }

    pub fn ensure_metadata(&mut self, ctx: &egui::Context, track: &Track) {
        if track.video_id.is_empty()
            || self.metadata.contains_key(&track.video_id)
            || self.in_flight_meta.contains(&track.video_id)
        {
            return;
        }

        self.in_flight_meta.insert(track.video_id.clone());
        let track_clone = track.clone();
        let tx = self.tx.clone();
        let sem = self.meta_semaphore.clone();
        let ctx = ctx.clone();

        tokio::spawn(async move {
            let Ok(_permit) = sem.acquire().await else {
                return;
            };
            let meta = fetch_enriched_meta(track_clone).await;
            let _ = tx.send(FetchOutcome::Metadata(meta));
            ctx.request_repaint();
        });
    }

    /// Render a track's artwork or an architectural glass placeholder if still loading.
    pub fn paint_track_artwork(
        &mut self,
        ui: &mut egui::Ui,
        rect: Rect,
        rounding: f32,
        track: Option<&Track>,
        theme: &ThemeTokens,
        large_hero: bool,
    ) {
        let r = Rounding::same(rounding);
        if let Some(t) = track {
            self.ensure_artwork(ui.ctx(), t);
            if let Some(entry) = self.artworks.get(&t.video_id) {
                let tex_size = entry.texture.size_vec2();
                let uv = cover_uv(tex_size, rect.size());
                ui.painter().rect_filled(rect, r, theme.glass_recessed);
                ui.painter().image(entry.texture.id(), rect, uv, Color32::WHITE);
                ui.painter()
                    .rect_stroke(rect, r, Stroke::new(1.0_f32, theme.border_strong));
                // Subtle glass corner specular glint
                ui.painter().line_segment(
                    [
                        egui::Pos2::new(rect.left() + rounding.max(4.0), rect.top() + 1.0),
                        egui::Pos2::new(rect.right() - rounding.max(4.0), rect.top() + 1.0),
                    ],
                    Stroke::new(1.0_f32, with_alpha(theme.rim_highlight, 130)),
                );
                return;
            }
        }

        // Tactile geometric fallback artwork
        ui.painter().rect_filled(rect, r, theme.glass_elevated);
        ui.painter()
            .rect_stroke(rect, r, Stroke::new(1.0_f32, theme.border));

        if large_hero {
            let c = rect.center();
            ui.painter()
                .circle_stroke(c, rect.width() * 0.28, Stroke::new(1.2_f32, theme.border_strong));
            ui.painter()
                .circle_stroke(c, rect.width() * 0.14, Stroke::new(1.0_f32, theme.accent_border));
        }

        let glyph = track
            .and_then(|t| t.title.as_deref())
            .and_then(|s| s.trim().chars().next())
            .filter(|ch| ch.is_alphanumeric())
            .map(|ch| ch.to_uppercase().to_string());

        if let (true, Some(letter)) = (large_hero, glyph) {
            ui.painter().text(
                rect.center(),
                egui::Align2::CENTER_CENTER,
                letter,
                egui::FontId::proportional(rect.height() * 0.28),
                with_alpha(theme.text_dim, 200),
            );
        } else {
            paint_icon(
                ui.painter(),
                rect.center(),
                rect.height() * if large_hero { 0.34 } else { 0.48 },
                IconKind::Waveform,
                theme.text_faint,
            );
        }
    }
}

fn cover_uv(tex: egui::Vec2, dst: egui::Vec2) -> Rect {
    if tex.x <= 0.0 || tex.y <= 0.0 || dst.x <= 0.0 || dst.y <= 0.0 {
        return Rect::from_min_max(egui::Pos2::ZERO, egui::Pos2::new(1.0, 1.0));
    }
    let tex_aspect = tex.x / tex.y;
    let dst_aspect = dst.x / dst.y;
    if (tex_aspect - dst_aspect).abs() < 0.01 {
        return Rect::from_min_max(egui::Pos2::ZERO, egui::Pos2::new(1.0, 1.0));
    }
    if tex_aspect > dst_aspect {
        let keep = dst_aspect / tex_aspect;
        let pad = (1.0 - keep) * 0.5;
        Rect::from_min_max(egui::Pos2::new(pad, 0.0), egui::Pos2::new(1.0 - pad, 1.0))
    } else {
        let keep = tex_aspect / dst_aspect;
        let pad = (1.0 - keep) * 0.5;
        Rect::from_min_max(egui::Pos2::new(0.0, pad), egui::Pos2::new(1.0, 1.0 - pad))
    }
}

async fn fetch_and_decode_artwork(
    video_id: &str,
    primary_url: &str,
    fallback_url: &str,
) -> Option<DecodedArtwork> {
    let cache_path = thumb_cache_dir().map(|d| d.join(format!("{video_id}.img")));

    let bytes = if let Some(path) = &cache_path {
        if let Ok(cached) = tokio::fs::read(path).await {
            if !cached.is_empty() {
                cached
            } else {
                download_image_bytes(primary_url, fallback_url, cache_path.as_deref()).await?
            }
        } else {
            download_image_bytes(primary_url, fallback_url, cache_path.as_deref()).await?
        }
    } else {
        download_image_bytes(primary_url, fallback_url, None).await?
    };

    let vid = video_id.to_string();
    tokio::task::spawn_blocking(move || decode_and_extract(vid, &bytes))
        .await
        .ok()
        .flatten()
}

async fn download_image_bytes(
    primary_url: &str,
    fallback_url: &str,
    cache_path: Option<&std::path::Path>,
) -> Option<Vec<u8>> {
    let mut bytes = curl_bytes(primary_url).await;
    if bytes.is_none() && fallback_url != primary_url {
        bytes = curl_bytes(fallback_url).await;
    }
    let bytes = bytes?;

    if let Some(path) = cache_path {
        if let Some(parent) = path.parent() {
            let _ = tokio::fs::create_dir_all(parent).await;
        }
        let _ = tokio::fs::write(path, &bytes).await;
    }
    Some(bytes)
}

async fn curl_bytes(url: &str) -> Option<Vec<u8>> {
    let output = Command::new("/usr/bin/curl")
        .args([
            "-fsSL",
            "--max-time",
            "8",
            "--connect-timeout",
            "4",
            "-H",
            "Accept: image/jpeg,image/png,*/*;q=0.5",
            url,
        ])
        .output()
        .await
        .ok()?;
    if output.status.success() && !output.stdout.is_empty() {
        Some(output.stdout)
    } else {
        None
    }
}

fn decode_and_extract(video_id: String, bytes: &[u8]) -> Option<DecodedArtwork> {
    let dyn_img = image::load_from_memory(bytes).ok()?;
    let dyn_img = if dyn_img.width() > MAX_ART_SIDE || dyn_img.height() > MAX_ART_SIDE {
        dyn_img.thumbnail(MAX_ART_SIDE, MAX_ART_SIDE)
    } else {
        dyn_img
    };
    let rgba_img = dyn_img.to_rgba8();
    let width = rgba_img.width() as usize;
    let height = rgba_img.height() as usize;
    let rgba = rgba_img.into_raw();
    let accent_color = extract_dominant_accent(&rgba);

    Some(DecodedArtwork {
        video_id,
        width,
        height,
        rgba,
        accent_color,
    })
}

/// Extract a refined, balanced dominant tint color from decoded artwork pixels.
fn extract_dominant_accent(rgba: &[u8]) -> Option<Color32> {
    let mut sum_r: f64 = 0.0;
    let mut sum_g: f64 = 0.0;
    let mut sum_b: f64 = 0.0;
    let mut weight_sum: f64 = 0.0;

    for chunk in rgba.chunks_exact(4).step_by(7) {
        let r = chunk[0] as f64;
        let g = chunk[1] as f64;
        let b = chunk[2] as f64;
        let a = chunk[3] as f64;
        if a < 128.0 {
            continue;
        }
        let max_c = r.max(g).max(b);
        let min_c = r.min(g).min(b);
        let lum = (max_c + min_c) * 0.5;
        let sat = if max_c > 1.0 {
            (max_c - min_c) / max_c
        } else {
            0.0
        };
        // Prefer chromatic midtones; avoid pure black/white washout
        if lum < 24.0 || lum > 235.0 {
            continue;
        }
        let w = 0.2 + sat * 2.4;
        sum_r += r * w;
        sum_g += g * w;
        sum_b += b * w;
        weight_sum += w;
    }

    if weight_sum <= 0.01 {
        return None;
    }
    Some(Color32::from_rgb(
        (sum_r / weight_sum).clamp(0.0, 255.0) as u8,
        (sum_g / weight_sum).clamp(0.0, 255.0) as u8,
        (sum_b / weight_sum).clamp(0.0, 255.0) as u8,
    ))
}

async fn fetch_enriched_meta(track: Track) -> EnrichedMeta {
    let local_cache = tokio::task::spawn_blocking({
        let t = track.clone();
        move || t.local_cache_info()
    })
    .await
    .ok()
    .flatten();

    let oembed_url = format!(
        "https://www.youtube.com/oembed?url=https://www.youtube.com/watch?v={}&format=json",
        track.video_id
    );

    let mut author_name = None;
    let mut provider_name = None;

    if let Some(bytes) = curl_bytes(&oembed_url).await {
        if let Ok(payload) = serde_json::from_slice::<OEmbedPayload>(&bytes) {
            author_name = payload.author_name;
            provider_name = payload.provider_name;
        }
    }

    let source_label = if local_cache.is_some() {
        "Local Cache · MPV".to_string()
    } else if let Some(ref provider) = provider_name {
        format!("{provider} · InnerTube")
    } else {
        "InnerTube Audio".to_string()
    };

    EnrichedMeta {
        video_id: track.video_id,
        author_name,
        source_label,
        local_cache,
    }
}

fn scan_local_audio_cache() -> HashMap<String, LocalCacheInfo> {
    let mut map = HashMap::new();
    let Some(dir) = audio_cache_dir() else {
        return map;
    };
    let Ok(entries) = std::fs::read_dir(dir) else {
        return map;
    };
    for entry in entries.flatten() {
        let name = entry.file_name();
        let name_str = name.to_string_lossy();
        let Some((video_id, ext)) = name_str.rsplit_once('.') else {
            continue;
        };
        if video_id.is_empty() || ext.is_empty() {
            continue;
        }
        if let Ok(meta) = entry.metadata() {
            map.insert(
                video_id.to_string(),
                LocalCacheInfo {
                    ext: ext.to_uppercase(),
                    bytes: meta.len(),
                },
            );
        }
    }
    map
}
