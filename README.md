# imgDito

Android (NativeActivity, C++17) app that watermarks images at full quality and combines them into a watermarked PDF.

## Build (Linux, core + tests)
```bash
git submodule update --init --recursive
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build
ctest --test-dir build --output-on-failure
```
