# Task: Separate the image preview widget

## Baseline and acceptance

- Baseline: `main` at `55806bc`, with a clean working tree.
- Move `ImagePreviewWidget` into its own header and source; remove its declaration and definition from the Viewer files.
- Preserve image painting, accessibility, widget ownership, public API and application behavior.

## Ownership and steps

| Step | Owner | Paths | State |
| --- | --- | --- | --- |
| Extract image preview widget | ui-builder | `src/app/desktop/imagePreviewWidget.*`, `imageViewerWidget.*` | Complete |
| Integrate and verify native image journey | Primary | `CMakeLists.txt`, documentation, build | Complete |

## Verification

- Release build, installation and all four CTest suites passed.
- Clang-format, C++ header convention and agent setup checks passed.
- In the installed native app with an isolated profile, the image-contours example rendered the preview and reported three objects. Capture: `build/image-preview-module/contours.png`.
