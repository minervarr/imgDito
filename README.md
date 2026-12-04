# imgDito

Android (NativeActivity, C++17, vk_canvas) app that watermarks images at full quality and combines them into a watermarked PDF.

- Text and/or PNG logo watermark; opacity, rotation, 9 anchors or tiled; live preview identical to the export.
- Image export keeps the source format and resolution (JPEG q98 4:4:4 with EXIF; PNG lossless). Output: `Pictures/imgDito/<name>_wm.<ext>`.
- PDF: one image per page at 150 dpi page size; JPEGs embedded byte-for-byte. Output: `Documents/imgDito/imgDito_<timestamp>.pdf`.

## Build and test (Linux, core + GUI models)
```bash
git submodule update --init --recursive
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build
ctest --test-dir build --output-on-failure
# Release (enables the 48 MP timing test):
cmake -S . -B build-rel -G Ninja -DCMAKE_BUILD_TYPE=Release && cmake --build build-rel && ctest --test-dir build-rel
```
PDF tests need `qpdf` and `pdfimages` (poppler) on PATH.

## Build and run (Android)
Needs Android SDK + NDK 29.0.14206865 (`ANDROID_HOME`) and `slangc`.
```bash
cd android && sh gradlew assembleDebug --no-daemon
adb install -r app/build/outputs/apk/debug/app-arm64-v8a-debug.apk   # or app-x86_64-debug.apk
adb shell appops set io.nava.imgdito MANAGE_EXTERNAL_STORAGE allow   # or grant in the app
adb logcat imgDito:V AndroidHost:V '*:S'
```
Usage: Add images -> Watermark... (text, logo, position) -> Export images or Make PDF.
