//! Native macOS window glass.
//!
//! The winit content view stays untouched: egui keeps drawing into it. We only
//! make the window and its layer transparent, so the desktop shows through the
//! egui surfaces. The painted backdrop supplies the frosted look.
//!
//! The native Core Image blur behind the window is off by default. It is a
//! full-window GPU pass on every frame and is too slow on older or low-power
//! machines. The painted frost gives the same look without the cost. Turn the
//! blur on with the Preferences toggle or LITEMUSIC_BLUR=1.

use std::sync::atomic::{AtomicUsize, Ordering};

static LAYER: AtomicUsize = AtomicUsize::new(0);
static FILTER: AtomicUsize = AtomicUsize::new(0);

/// Enable or disable the Core Image blur behind the window. Can be called at
/// any time after `install_window_glass`; the filter is created on first use.
#[cfg(target_os = "macos")]
pub fn set_window_blur(on: bool) {
    use objc2_foundation::NSString;

    let layer = LAYER.load(Ordering::Relaxed) as *mut objc2::runtime::AnyObject;
    if layer.is_null() {
        return;
    }
    unsafe {
        if !on {
            let nil: *mut objc2::runtime::AnyObject = std::ptr::null_mut();
            let _: () = objc2::msg_send![layer, setBackgroundFilters: nil];
            return;
        }
        let mut filter = FILTER.load(Ordering::Relaxed) as *mut objc2::runtime::AnyObject;
        if filter.is_null() {
            let Some(filter_cls) = objc2::runtime::AnyClass::get(c"CIFilter") else {
                return;
            };
            let blur_name = NSString::from_str("CIGaussianBlur");
            filter = objc2::msg_send![filter_cls, filterWithName: &*blur_name];
            if filter.is_null() {
                return;
            }
            if let Some(number_cls) = objc2::runtime::AnyClass::get(c"NSNumber") {
                let radius_key = NSString::from_str("inputRadius");
                let radius: *mut objc2::runtime::AnyObject =
                    objc2::msg_send![number_cls, numberWithDouble: 18.0f64];
                let _: () = objc2::msg_send![filter, setValue: radius, forKey: &*radius_key];
            }
            FILTER.store(filter as usize, Ordering::Relaxed);
        }
        if let Some(array_cls) = objc2::runtime::AnyClass::get(c"NSArray") {
            let filters: *mut objc2::runtime::AnyObject =
                objc2::msg_send![array_cls, arrayWithObject: filter];
            let _: () = objc2::msg_send![layer, setBackgroundFilters: filters];
        }
        if let Some(number_cls) = objc2::runtime::AnyClass::get(c"NSNumber") {
            let true_number: *mut objc2::runtime::AnyObject =
                objc2::msg_send![number_cls, numberWithBool: 1i32];
            let uses_key = NSString::from_str("layerUsesCoreImageFilters");
            let _: () = objc2::msg_send![layer, setValue: true_number, forKey: &*uses_key];
        }
    }
}

#[cfg(not(target_os = "macos"))]
pub fn set_window_blur(_on: bool) {}

/// Make the window transparent so the desktop paints behind the egui layer.
/// Returns true when the layer is ready. Blur is still off until
/// `set_window_blur(true)`.
#[cfg(target_os = "macos")]
pub fn install_window_glass(cc: &eframe::CreationContext<'_>) -> bool {
    use objc2_app_kit::{NSColor, NSView};
    use raw_window_handle::{HasWindowHandle, RawWindowHandle};

    unsafe {
        let Ok(handle) = cc.window_handle() else {
            return false;
        };
        let RawWindowHandle::AppKit(appkit) = handle.as_raw() else {
            return false;
        };
        let view = appkit.ns_view.as_ptr().cast::<NSView>();
        let content = &*view;
        let Some(window) = content.window() else {
            return false;
        };

        window.setOpaque(false);
        window.setBackgroundColor(Some(&NSColor::clearColor()));

        content.setWantsLayer(true);
        let layer: *mut objc2::runtime::AnyObject = objc2::msg_send![content, layer];
        if layer.is_null() {
            return false;
        }
        let _: () = objc2::msg_send![layer, setOpaque: false];
        let nil: *mut objc2::runtime::AnyObject = std::ptr::null_mut();
        let _: () = objc2::msg_send![layer, setBackgroundColor: nil];
        LAYER.store(layer as usize, Ordering::Relaxed);
        eprintln!("[glass] transparent window installed");
        true
    }
}

#[cfg(not(target_os = "macos"))]
pub fn install_window_glass(_cc: &eframe::CreationContext<'_>) -> bool {
    false
}
