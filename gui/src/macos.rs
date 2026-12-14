//! Native macOS window glass.
//!
//! The winit content view stays untouched: egui keeps drawing into it. We only
//! make the window and its layer transparent, so the desktop shows through the
//! egui surfaces. The painted backdrop supplies the frosted look.

use std::sync::atomic::{AtomicUsize, Ordering};

static LAYER: AtomicUsize = AtomicUsize::new(0);
static FILTER: AtomicUsize = AtomicUsize::new(0);

/// Turn the native blur off in full screen: there is no desktop behind the
/// full-screen space, so the filter only samples black. The painted backdrop
/// then supplies the colour.
#[cfg(target_os = "macos")]
pub fn set_window_blur(on: bool) {
    let layer = LAYER.load(Ordering::Relaxed) as *mut objc2::runtime::AnyObject;
    let filter = FILTER.load(Ordering::Relaxed) as *mut objc2::runtime::AnyObject;
    if layer.is_null() {
        return;
    }
    unsafe {
        if on && !filter.is_null() {
            if let Some(array_cls) = objc2::runtime::AnyClass::get(c"NSArray") {
                let filters: *mut objc2::runtime::AnyObject =
                    objc2::msg_send![array_cls, arrayWithObject: filter];
                let _: () = objc2::msg_send![layer, setBackgroundFilters: filters];
            }
        } else {
            let nil: *mut objc2::runtime::AnyObject = std::ptr::null_mut();
            let _: () = objc2::msg_send![layer, setBackgroundFilters: nil];
        }
    }
}

#[cfg(not(target_os = "macos"))]
pub fn set_window_blur(_on: bool) {}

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

        // Frosted glass: Core Animation blurs whatever is behind the layer.
        // This blur repaints the whole window on every frame and makes the app
        // slow, so it is off by default. The painted backdrop gives the frost
        // instead. Set LITEMUSIC_NATIVE_BLUR=1 to turn it back on.
        if std::env::var_os("LITEMUSIC_NATIVE_BLUR").is_none() {
            eprintln!("[glass] transparent window installed (painted frost)");
            return false;
        }
        if let Some(filter_cls) = objc2::runtime::AnyClass::get(c"CIFilter") {
            let blur_name = objc2_foundation::NSString::from_str("CIGaussianBlur");
            let filter: *mut objc2::runtime::AnyObject =
                objc2::msg_send![filter_cls, filterWithName: &*blur_name];
            if !filter.is_null() {
                if let Some(number_cls) = objc2::runtime::AnyClass::get(c"NSNumber") {
                    let radius_key = objc2_foundation::NSString::from_str("inputRadius");
                    let radius: *mut objc2::runtime::AnyObject =
                        objc2::msg_send![number_cls, numberWithDouble: 26.0f64];
                    let _: () = objc2::msg_send![filter, setValue: radius, forKey: &*radius_key];
                }
                if let Some(array_cls) = objc2::runtime::AnyClass::get(c"NSArray") {
                    let filters: *mut objc2::runtime::AnyObject =
                        objc2::msg_send![array_cls, arrayWithObject: filter];
                    let _: () = objc2::msg_send![layer, setBackgroundFilters: filters];
                }
                let true_number: *mut objc2::runtime::AnyObject = objc2::msg_send![
                    objc2::runtime::AnyClass::get(c"NSNumber").unwrap(),
                    numberWithBool: 1i32
                ];
                let uses_key = objc2_foundation::NSString::from_str("layerUsesCoreImageFilters");
                let _: () = objc2::msg_send![layer, setValue: true_number, forKey: &*uses_key];
                LAYER.store(layer as usize, Ordering::Relaxed);
                FILTER.store(filter as usize, Ordering::Relaxed);
                eprintln!("[glass] frosted window installed");
                return true;
            }
        }
        eprintln!("[glass] transparent window installed");
        true
    }
}

#[cfg(not(target_os = "macos"))]
pub fn install_window_glass(_cc: &eframe::CreationContext<'_>) -> bool {
    false
}
