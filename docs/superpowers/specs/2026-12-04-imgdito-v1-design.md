# imgDito v1: Design and Plan

## Context
imgDito is a new Android app; the repo is empty with no commits. It is the start of a general image editor. Version 1 does two jobs:
1. Add a watermark to images while keeping the highest possible quality.
2. Combine several images (about 4) into one watermarked PDF.

Watermarking existing PDFs is planned for later.

Constraints from the user:
- A NativeActivity app in C/C++, with Java reached only through JNI.
- Follow Matrix_Player's patterns (`/home/nerio/code/minervarr/Matrix_Player`).

## Decisions made with the user
- **Watermark:** text, a logo (PNG with alpha), or both together.
- **PDF:** one image per page, and each page takes its image's size and aspect ratio. Images are never scaled down.
- **Single-image export:** same format as the input. A JPEG is re-encoded at q≈98 with 4:4:4 chroma (no subsampling). A PNG stays PNG and is lossless.
- **UI stack:** reuse **vk_canvas** as a git submodule (Vulkan, widgets, FreeType text, app_shell Android host, img_decode_kit plus turbojpeg).
- **File picking:** use the **simplest picker possible now**, built on archive_engine (`arc::fs`). A separate **file explorer project** will replace it later; this is recorded as a TODO.

## Approaches considered
- **UI:** vk_canvas (chosen) or a fresh GLES3 + stb_truetype UI. vk_canvas already has the widgets, the text engine and the Android host, and it can grow into a full editor.
- **Picker:**
  - Android SAF picker with a small Java onActivityResult hook. Rejected: the user wants it to go through archive_engine.
  - A polished reusable picker now. Deferred to the separate file explorer project.
  - A simple list picker in imgDito using `arc::fs::listDir` behind an interface (chosen).

## Goals / non-goals / anti-goals
- **Goals:** text and logo watermarks; full-resolution export; images to PDF with no recompression of JPEGs; a live preview that matches the export.
- **Non-goals (v1):** watermarking existing PDFs, filters and editing tools, cloud files, iOS or desktop releases, Play Store.
- **Anti-goals:**
  - A visible loss of quality.
  - A downscaled export.
  - Losing the EXIF rotation (photos coming out sideways).
  - A preview that doesn't match the export.

## Repo layout (new)
```
imgDito/
  framework/vk_canvas        (submodule: github.com/minervarr/Vk_Canvas_Lb_LAW)
  framework/archive_engine   (submodule: github.com/minervarr/archive_engine; arc_fs only)
  core/        platform-independent C++17: no UI, no JNI; unit-tested on Linux
    image_io.{hh,cc}     decode full-res (turbojpeg / stb_image), EXIF orientation, encode JPEG (tjCompress2) / PNG
    watermark.{hh,cc}    WatermarkSpec + renderLayer(spec, w, h) -> RGBA (FreeType text, logo resample, rotate, opacity, tiled)
    compose.{hh,cc}      alpha-composite layer onto image
    pdf_writer.{hh,cc}   minimal PDF 1.4 writer
    tests/
  gui/         screens on vk_canvas widgets
    file_source.hh       IFileSource interface (the seam the future explorer plugs into)
    simple_picker.{hh,cc} v1 picker implementing IFileSource
    home_view, editor_view, export_view
  android/     Gradle (AGP/NDK as in Matrix_Player), CMakeLists.txt, main.cc, manifest, Activity subclass
  docs/superpowers/specs/2026-12-04-imgdito-v1-design.md
  TODO.md
```

## Key design points
- **Android host.** Copy the structure of `Matrix_Player/android/`:
  - `app/build.gradle`: compileSdk 36, NDK 29, minSdk 30. Use 30 rather than 26 because `MANAGE_EXTERNAL_STORAGE` and the `arc` Android library require it.
  - ABIs: arm64-v8a and x86_64.
  - `CMakeLists.txt`: native_app_glue, the `-u ANativeActivity_onCreate` link flag, the libjpeg-turbo `ExternalProject` block (`Matrix_Player/android/CMakeLists.txt` ~55-120), the shader compile through `VceShaders.cmake`, and the `afterEvaluate` hook that makes the merge-assets tasks depend on `buildCMake*`.
  - `ImgDitoActivity extends io.nava.appshell.AppShellActivity` holds only `System.loadLibrary`, so imgDito adds no Java logic of its own.
  - **Do not copy** Matrix_Player's keystore or passwords. Use debug signing.
- **Entry point.** `android/src/main.cc` follows `Matrix_Player/android/src/main.cc`:
  - `arc::fs::setPlatformDirs`, `setAllFilesAccess`, `layout("imgdito")`
  - then `AndroidHost` and the app window
- **Storage.** `MANAGE_EXTERNAL_STORAGE`, requested through `app_shell/os/storage_permission` (`request_all_files_access` / `has_all_files_access`). The app is sideload-only.
- **Simple picker (v1).**
  - It uses `arc::fs::listDir`, keeps folders plus files filtered by extension (jpg/jpeg/png), and supports multi-select with ordering.
  - It starts in `Layout::pictures`, with shortcut rows for Pictures, DCIM, Downloads and Documents.
  - The UI is a `drawScrollList` with a parent row, following Matrix_Player's `drawFolderPicker` (`gui/src/player_view.cc` ~7868-7990).
  - Everything goes through `IFileSource`, so the future explorer can replace it.
- **Watermark rendering.** One CPU function renders both the preview and the export, which is what guarantees they match:
  - **Text:** rasterized with FreeType (vendored in vk_canvas's font engine), using a TTF shipped as an asset.
  - **Logo:** resampled with `img_decode_kit::resampleRGBA` (Magic Kernel Sharp).
  - **Parameters:** text, color, size as a % of the image's short side, opacity, rotation, 9-point position or tiled, and logo scale.
  - **Preview:** the same function renders the layer at screen resolution, and it is drawn over the photo texture.
- **Image export.**
  - Decode at full resolution.
  - Apply the EXIF orientation.
  - Composite the watermark layer.
  - JPEG: re-encode at q98 with 4:4:4 and copy the EXIF block (orientation reset to 1).
  - PNG: write PNG.
  - Output goes to `Pictures/imgDito/<name>_wm.<ext>`, then a MediaScanner scan runs through JNI so the Gallery sees it. Use the existing `publish_image` in `activity_bridge` if it fits better.
- **PDF export (lossless path).** For each page:
  - **JPEG:** embedded byte-for-byte as `/DCTDecode`. EXIF orientation is handled with the page's `cm` matrix, so it never needs a re-encode.
  - **PNG:** pixels go in as `/FlateDecode` through the NDK's system `libz`.
  - **Watermark:** a second image XObject with an `/SMask` alpha, drawn on top.
  - **Page size:** MediaBox equals the pixel size × 72 / 150 dpi (the builder picks the dpi constant).
  - **Output:** `Documents/imgDito/<name>.pdf`.
- **Threading.** Exports run on a worker thread. It signals completion with `host->postAppEvent`, following the art-decode worker pattern in `Matrix_Player/gui/src/player_view.cc` ~2630.

## Screens
1. **Home:** the selected images as a reorderable list with thumbnails; buttons for "Add images", "Watermark", "Export images" and "Make PDF".
2. **Picker:** the simple list picker described above.
3. **Editor:** the preview with the current image swipeable, and controls built from text field, slider, segmented and dropdown widgets. "Pick logo" reuses the picker.
4. **Export:** progress, then the result paths.

## TODO.md content (to create)
- [ ] **New project: file explorer.** A standalone, reusable, polished file explorer:
  - data layer in archive_engine: typed listing, an image/PDF MediaStore query, thumbnail cache, recent and favorite folders
  - UI in vk_canvas: thumbnail grid, breadcrumbs, multi-select
- [ ] **Replace imgDito's `SimplePicker` with the file explorer** through `IFileSource`, then delete `gui/simple_picker.*`.
- [ ] Watermark existing PDFs.
- [ ] Accept images from Android "Share to" / "Open with".
- [ ] Advanced editing: crop, rotate, filters.

## Implementation order
1. Scaffold the repo:
   - add the submodules
   - `core/` CMake and unit tests, built on Linux first
   - the Android Gradle and CMake skeleton that opens an empty vk_canvas window
2. `core/image_io` + tests: decode, EXIF orientation, JPEG and PNG encode.
3. `core/watermark` + `compose` + tests: golden-pixel checks for opacity and position.
4. `core/pdf_writer` + tests: output opens in `qpdf --check`, and `pdfimages` shows the JPEG bytes unchanged.
5. `gui/`: IFileSource, SimplePicker, Home, Editor (live preview), Export.
6. The Android wiring: permission flow, MediaScanner, export worker.
7. Write `TODO.md` and the design spec in `docs/superpowers/specs/`, then commit with `git_wrapper`.

## Verification
- **Linux:** `cmake -B build core && ctest` runs the core unit tests: encode/decode roundtrip PSNR > 45 dB at q98, watermark pixel checks, and PDF validity through `qpdf --check`.
- **PDF quality:** `pdfimages -list out.pdf` shows the JPEG pages as `jpeg` at the original resolution, and their bytes are identical to the source files (`cmp`).
- **Android build:** `cd android && sh gradlew assembleDebug --no-daemon`, then `adb install` and `adb logcat imgDito:V '*:S'`.
- **On the device:**
  - grant all-files access
  - pick 4 photos (including one taken in portrait)
  - add text and a logo watermark
  - export the images, then make a PDF
  - check the Gallery and a PDF viewer: right orientation, full resolution, and the watermark exactly where the preview showed it
- **Git:** use `git_wrapper`, never plain `git`.
