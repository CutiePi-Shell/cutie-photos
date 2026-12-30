# Cutie Photos

A clean, modular photo viewer and photo editor for Cutie Shell.

## Architecture (Easy to Navigate)

### C++ Backend (`src/`)
- `editstate.h`: Plain value struct storing all non-destructive edit parameters, markup strokes, and text overlays (powers Undo/Redo).
- `imagepipeline.h/.cpp`: Pure, stateless image-processing functions (geometry, straighten, color/tone adjustments, filters, auto-enhance, mosaic blur, and markup rendering).
- `exifparser.h/.cpp`: Dependency-free JPEG EXIF metadata reader and 64-bin RGB histogram calculator.
- `photoeditor.h/.cpp`: Stateful editor controller with Undo/Redo stacks, live preview + live filter thumbnail provider (`image://editor/...`), and export options.
- `photomodel.h/.cpp`: Gallery model scanning `Pictures` and `Downloads`, with search, sort, date grouping, favorites, custom albums, and Trash/Restore.

### QML UI (`src/qml/`)
- `GalleryPage.qml`: Date-grouped photo overview, search, sort menu, filter/album chips, Trash view, and long-press multi-select batch actions.
- `PhotoViewerPage.qml` & `ZoomablePhoto.qml`: Hero zoom-in animation, left/right swipe, pinch-to-zoom, swipe-down to dismiss, bottom filmstrip scrubber, slideshow mode, and 3-dots submenu.
- `PhotoDetailsDialog.qml`: Camera EXIF tags, file details, and live RGB histogram chart.
- `PhotoEditorPage.qml`: Editor shell coordinating `EditorAdjustPanel.qml`, `EditorFilterPanel.qml`, `EditorTransformPanel.qml`, `EditorMarkupPanel.qml`, and `EditorExportDialog.qml`.

## Building & Testing

```bash
cmake -B build -DBUILD_TESTING=ON
cmake --build build
ctest --test-dir build --output-on-failure
```
