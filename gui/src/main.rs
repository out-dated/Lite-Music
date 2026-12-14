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

use anyhow::Result;
use eframe::egui;

use crate::app::LiteMusicApp;

#[tokio::main]
async fn main() -> Result<()> {
    let options = eframe::NativeOptions {
        viewport: egui::ViewportBuilder::default()
            .with_inner_size([1220.0, 800.0])
            .with_min_inner_size([920.0, 640.0])
            .with_title("Lite Music")
            .with_transparent(true)
            .with_fullsize_content_view(true)
            // The app draws its own header. Hide the native title text so the
            // two headers never sit on top of each other.
            .with_title_shown(false),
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
