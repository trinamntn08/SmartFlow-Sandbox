# The samples that ship with the app

The demo code supplies workflows you can try as soon as the app opens. It reads sample JSON files and registers the operations those files refer to. The desktop setup hands the workspace widget a registry, an initial workspace, named presets, and a Viewer. The [command-line runner](../runner/README.md) also uses the demo operations.

**Number scale** comes from [number.graph.json](../../../examples/number.graph.json). Its `constant` operation provides `7` and its `multiply-python` operation calls [`scale()`](../../../examples/scale.py) with factor `3`. The registry also offers a C++ multiply under the same `number.scale` step type. **Image contours** comes from [image-contours.graph.json](../../../examples/image-contours.graph.json). Its operations go from a source image through grayscale, blur, threshold, and contour detection. With the provided sample, the Viewer shows outlines and a count of three objects.

## Start reading here

- [`desktopDemo.cpp`](desktopDemo.cpp) has `createDesktopWorkspace()`. Look at which file sets the initial workspace widget state, which files become presets, and how the factory guards the Viewer until the workspace widget adopts it.
- [`demo.cpp`](demo.cpp) has `addNumberSteps()`. Compare how the C++ multiply callable and the Python adapter are registered under the same step type.
- [`imageDemo.cpp`](imageDemo.cpp) has `addImageSteps()`. Look for the `image.contours` registration and its named image and count outputs.

[Architecture walkthrough](../../../docs/architecture.md#b7-a-run-end-to-end) · [Desktop startup](../desktop/README.md) · [Graph model](../../flow/README.md)
