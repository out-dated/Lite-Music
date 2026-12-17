//! Lite Music - Liquid-Glass Desktop GUI
//! Modular Rust frontend communicating asynchronously with the `litemusic-daemon` backend.

mod app;
mod daemon;
mod glass;
mod macos;
mod metadata;
mod model;
mod motion;
mod theme;
mod views;

use std::sync::Arc;

use anyhow::Result;
use eframe::egui;

use crate::app::LiteMusicApp;

/// App icon embedded in the binary. Without this, eframe shows its default
/// "e" logo in the macOS Dock instead of our own icon.
fn app_icon() -> Option<Arc<egui::IconData>> {
    let bytes = include_bytes!("../../packaging/icon-app.png");
    let image = image::load_from_memory(bytes).ok()?.to_rgba8();
    let (width, height) = image.dimensions();
    Some(Arc::new(egui::IconData {
        rgba: image.into_raw(),
        width,
        height,
    }))
}

#[tokio::main]
async fn main() -> Result<()> {
    let mut viewport = egui::ViewportBuilder::default()
        .with_inner_size([1220.0, 800.0])
        .with_min_inner_size([920.0, 640.0])
        .with_title("Lite Music")
        .with_transparent(true)
        .with_fullsize_content_view(true)
        // The app draws its own header. Hide the native title text so the
        // two headers never sit on top of each other.
        .with_title_shown(false);
    if let Some(icon) = app_icon() {
        viewport = viewport.with_icon(icon);
    }
    let options = eframe::NativeOptions {
        viewport,
        ..Default::default()
    };

    eframe::run_native(
        "Lite Music",
        options,
        Box::new(|cc| Ok(Box::new(LiteMusicApp::new(cc)))),
    )
    .map_err(|e| anyhow::anyhow!("failed to run Lite Music GUI: {e}"))?;

    Ok(())
}
