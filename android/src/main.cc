#include <android_native_app_glue.h>
#include <android/log.h>

#include <exception>
#include <memory>

#include "android_host.hh"        // app_shell: the Android Host
#include "arc/fs/paths.hh"        // archive_engine: storage layout
#include "arc/fs/volume.hh"       // setAllFilesAccess()
#include "storage_permission.hh"  // app_shell: has_all_files_access()
#include "app_window.hh"

#define LOG_TAG "imgDito"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, LOG_TAG, __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, LOG_TAG, __VA_ARGS__)

// Android entry point. When android_main() returns the activity finishes, so each failure
// path logs before returning. Watch with: adb logcat imgDito:V AndroidHost:V '*:S'
void android_main(android_app* state) {
    LOGI("phase 1/4: entry");
    {
        arc::fs::PlatformDirs dirs;
        if (state->activity->internalDataPath) dirs.privateDir = state->activity->internalDataPath;
        arc::fs::setPlatformDirs(dirs);
        arc::fs::setAllFilesAccess(has_all_files_access(state));
    }
    try {
        AppWindow win;
        LOGI("phase 2/4: create()");
        if (!win.create(std::make_unique<AndroidHost>(state))) {
            LOGE("create() failed; the line above is the reason");
            return;
        }
        LOGI("phase 3/4: run()");
        win.run();
        LOGI("phase 4/4: shutdown");
        win.shutdown();
    } catch (const std::exception& e) {
        LOGE("FATAL: unhandled exception: %s", e.what());
    } catch (...) {
        LOGE("FATAL: unhandled non-standard exception");
    }
}
