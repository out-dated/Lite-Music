//! Animation state machine for search bar slide-up motion, artwork tint transitions,
//! and playback micro-animations.

use eframe::egui::{self, Color32};
use crate::theme::lerp_color;

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum SearchMode {
    /// Resting lower-middle capsule while browsing the studio stage.
    LowerMid,
    /// Slid smoothly upward into the active top search & filter header.
    TopHeader,
}

pub struct MotionState {
    pub search_mode: SearchMode,
    /// Normalized animation progress: 0.0 = LowerMid, 1.0 = TopHeader.
    pub search_progress: f32,
    pub search_velocity: f32,
    /// Requests that the search input gains keyboard focus on the next frame.
    pub focus_search_input: bool,

    /// Smoothly cross-faded dominant color extracted from the active track's artwork.
    pub ambient_tint: Option<Color32>,
    pub ambient_tint_target: Option<Color32>,
    pub tint_blend: f32,

    /// Continuous phase (seconds) for equalizer bars & subtle live telemetry.
    pub eq_phase: f32,
}

impl Default for MotionState {
    fn default() -> Self {
        Self {
            search_mode: SearchMode::LowerMid,
            search_progress: 0.0,
            search_velocity: 0.0,
            focus_search_input: false,
            ambient_tint: None,
            ambient_tint_target: None,
            tint_blend: 1.0,
            eq_phase: 0.0,
        }
    }
}

impl MotionState {
    pub fn activate_search(&mut self, focus: bool) {
        self.search_mode = SearchMode::TopHeader;
        if focus {
            self.focus_search_input = true;
        }
    }

    pub fn collapse_search(&mut self) {
        self.search_mode = SearchMode::LowerMid;
        self.focus_search_input = false;
    }

    pub fn is_search_active(&self) -> bool {
        self.search_mode == SearchMode::TopHeader
    }

    pub fn set_target_artwork_tint(&mut self, color: Option<Color32>) {
        if self.ambient_tint_target != color {
            self.ambient_tint_target = color;
            if self.ambient_tint.is_none() {
                self.ambient_tint = color;
                self.tint_blend = 1.0;
            } else {
                self.tint_blend = 0.0;
            }
        }
    }

    pub fn current_tint(&self, fallback: Color32) -> Color32 {
        match (self.ambient_tint, self.ambient_tint_target) {
            (Some(prev), Some(next)) => lerp_color(prev, next, ease_out_cubic(self.tint_blend)),
            (None, Some(next)) => next,
            (Some(prev), None) => lerp_color(prev, fallback, ease_out_cubic(self.tint_blend)),
            (None, None) => fallback,
        }
    }

    /// Advance all active animations by frame delta and request repaint if any remain in flight.
    /// `low_power` slows the equalizer clock to save CPU on slow machines.
    pub fn step(
        &mut self,
        ctx: &egui::Context,
        reduce_motion: bool,
        is_playing: bool,
        low_power: bool,
    ) {
        let dt = ctx.input(|i| i.stable_dt).clamp(0.001, 0.05);
        let mut animating = false;

        let target = match self.search_mode {
            SearchMode::LowerMid => 0.0_f32,
            SearchMode::TopHeader => 1.0_f32,
        };

        if reduce_motion {
            self.search_progress = target;
            self.search_velocity = 0.0;
        } else {
            // Critically damped spring for liquid-smooth slide-up / collapse without overshoot jitter.
            let stiffness = 190.0_f32;
            let damping = 26.5_f32;
            let displacement = target - self.search_progress;
            let accel = displacement * stiffness - self.search_velocity * damping;
            self.search_velocity += accel * dt;
            self.search_progress += self.search_velocity * dt;

            if (target - self.search_progress).abs() < 0.001 && self.search_velocity.abs() < 0.005 {
                self.search_progress = target;
                self.search_velocity = 0.0;
            } else {
                self.search_progress = self.search_progress.clamp(0.0, 1.0);
                animating = true;
            }
        }

        if self.tint_blend < 1.0 {
            if reduce_motion {
                self.tint_blend = 1.0;
                self.ambient_tint = self.ambient_tint_target;
            } else {
                self.tint_blend = (self.tint_blend + dt * 2.4).min(1.0);
                if self.tint_blend >= 1.0 {
                    self.ambient_tint = self.ambient_tint_target;
                } else {
                    animating = true;
                }
            }
        }

        let mut eq_only = false;
        if is_playing && !reduce_motion {
            self.eq_phase = (self.eq_phase + dt) % 1000.0;
            eq_only = !animating;
            animating = true;
        }

        if animating {
            // The equalizer bars are a tiny detail. 15 frames per second are
            // smooth enough, and 8 on slow machines. Each extra frame costs a
            // full window redraw.
            if eq_only {
                let ms = if low_power { 180 } else { 100 };
                ctx.request_repaint_after(std::time::Duration::from_millis(ms));
            } else {
                ctx.request_repaint();
            }
        }
    }
}

pub fn ease_out_cubic(t: f32) -> f32 {
    let t = t.clamp(0.0, 1.0);
    1.0 - (1.0 - t).powi(3)
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn search_motion_transitions_cleanly() {
        let mut motion = MotionState::default();
        assert_eq!(motion.search_mode, SearchMode::LowerMid);
        assert!(!motion.is_search_active());

        motion.activate_search(true);
        assert_eq!(motion.search_mode, SearchMode::TopHeader);
        assert!(motion.is_search_active());
        assert!(motion.focus_search_input);

        motion.collapse_search();
        assert_eq!(motion.search_mode, SearchMode::LowerMid);
        assert!(!motion.focus_search_input);
    }
}
