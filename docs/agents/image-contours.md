# Task — Add an image contour demo

## Baseline and acceptance

- Clean `main` and `origin/main` at `8091391`.
- **Graph → Workflows → Image contours** opens a runnable sample workflow. The Viewer shows the detected outlines and lets users inspect the intermediate images or load their own image.
- Keep the number workflow as the default. Keep the image operations in the sandbox registry, use version-1 graphs and typed ports, and use the existing Qt host Viewer and input context hooks. Image bytes travel as JSON-compatible PNG data. A file picked by the user supplies pixels through input context, which also gives the runner a new cache identity when its contents change.

## Ownership and steps

| Step | Owner/role | Exclusive paths | Dependencies | State |
| --- | --- | --- | --- | --- |
| Integrate image preset and standalone Viewer | `ui-builder` | `src/app/desktop/main.cpp`, `src/app/desktop/imageViewerWidget.*`, `src/workspace/ui/inspection.cpp` | Image value and reader interfaces | Verified in installed app |
| Register native operators and bundle example graph | Primary | `src/app/demo/imageDemo.*`, `src/app/demo/demo.h`, `src/app/runner/main.cpp`, `examples/image-contours.graph.json`, `CMakeLists.txt` | Existing interfaces | Verified in installed app and runner |
| Exercise example and edge cases through CLI, then verify install and native journey | Primary | `tests/test_python_host.py`, README, architecture and this record | Implemented demo | Passed |

## Verification

| Command or native journey | Result | Evidence or gap |
| --- | --- | --- |
| `cmake --build build --config Release --parallel 8` and `ctest --test-dir build -C Release --output-on-failure` | 3/3 passed | MSVC x64 and Qt 6.11.1, 25.14 s of CTest |
| `cmake --install build --config Release --prefix "$PWD/build/image-contours/install"` | Passed | Installed image graph, Qt runtime and both application entry points |
| `python tests/test_python_host.py build/image-contours/install -v`, repeated with the installed `libexec/python/python.exe` | 9/9 passed in each environment | Includes the contour graph, custom image, area filter, invalid payload, and a host-owned `image.blur@1` registration |
| Configure and build installed `examples/qt-host`, then run `build/image-contours/host/Release/embedded-flow.exe --verify` with the installed runtime and plugins | Passed | Exit 0 after receiving the host greeting |
| `python build/image-contours/native_demo.py <installed exe> build/image-contours/screenshots` | Passed | Opened the preset in an isolated profile, ran to three objects, switched Viewer to blur and back, ran a chosen PNG to two objects and restored the sample. Captures are under `build/image-contours/screenshots/`. |
| `python tests/desktop.py <installed exe> build/image-contours/desktop` through the local Windows UI Automation dependencies | Passed | Numeric result 21, zoom, divider edits, panel swap and recovery |
| Read-only review and independent CLI tests | Passed | Rechecked host registration precedence and a 1024 × 1024 16-bit RGBA input after fixes. Compared 24 blur and 50 contour cases to reference results. |

## Resume

- The image operations use Qt image data and the existing runner. The standalone Viewer uses application input context for local image files. File selection lasts for the workspace widget session, and project files store the graph and its parameters.
- The contour output outlines connected foreground regions from the threshold mask. `Minimum area` controls which regions are outlined and counted.
- Verification covers the local Windows MSVC/Qt build and install.
