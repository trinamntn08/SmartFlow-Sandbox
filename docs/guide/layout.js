// Where each control is in the screenshots, measured in the running app.
// size: the picture in app pixels. at: its corner in the main window, for menus and dialogs.
// areas: x, y, width and height of each control inside its own picture.
// Replace these values together with the files in images/.
window.GUIDE_LAYOUT = {
  "build": {
    size: [1240, 780],
    at: [0, 0],
    areas: {
      "add-node": [517, 93, 75, 24],
      "method": [780, 140, 442, 46],
      "brand": [44, 12, 58, 32],
      "canvas": [9, 123, 753, 350],
      "close-canvas": [733, 61, 23, 22],
      "close-gantt": [733, 486, 23, 22],
      "close-inspector": [1202, 61, 23, 22],
      "close-viewer": [1202, 486, 23, 22],
      "divider-columns": [763, 56, 7, 716],
      "divider-rows": [8, 474, 1224, 7],
      "file": [114, 12, 75, 32],
      "fit-graph": [681, 436, 68, 24],
      "gantt-queue": [592, 552, 78, 60],
      "gantt-rows": [18, 551, 735, 211],
      "gantt-run": [670, 552, 82, 60],
      "gantt-state": [119, 552, 96, 60],
      "gantt-step": [19, 552, 100, 60],
      "gantt-timeline": [215, 552, 377, 60],
      "graph-menu": [193, 12, 150, 32],
      "input-number": [780, 241, 442, 46],
      "inspector-report": [780, 293, 442, 16],
      "inspector-title": [780, 96, 442, 16],
      "mode": [355, 12, 62, 32],
      "node-scale": [447, 193, 226, 95],
      "node-source": [99, 193, 226, 95],
      "panel-canvas": [8, 56, 755, 418],
      "panel-gantt": [8, 481, 755, 291],
      "panel-inspector": [770, 56, 462, 418],
      "panel-viewer": [770, 481, 462, 291],
      "param-factor": [780, 192, 442, 43],
      "port-scale-in0": [438, 254, 18, 18],
      "port-scale-out0": [664, 254, 18, 18],
      "port-source-out0": [316, 254, 18, 18],
      "redo": [679, 93, 75, 24],
      "remove-node": [780, 315, 442, 24],
      "run": [1037, 12, 108, 32],
      "run-settings": [1149, 12, 75, 32],
      "selector-canvas": [19, 60, 708, 24],
      "selector-gantt": [19, 485, 708, 24],
      "selector-inspector": [781, 60, 415, 24],
      "selector-viewer": [781, 485, 415, 24],
      "status": [825, 12, 200, 32],
      "step-chooser": [17, 93, 494, 24],
      "timeline-fit": [678, 521, 75, 24],
      "timeline-in": [597, 521, 75, 24],
      "timeline-legend": [18, 521, 144, 24],
      "timeline-out": [516, 521, 75, 24],
      "undo": [598, 93, 75, 24],
      "viewed-port": [781, 520, 440, 16],
      "viewer-value": [781, 542, 440, 221],
      "wire-source-scale": [325, 254, 122, 18],
      "zoom-in": [655, 437, 22, 22],
      "zoom-label": [621, 436, 30, 24],
      "zoom-out": [595, 437, 22, 22]
    }
  },
  "log": {
    size: [1080, 720],
    at: [0, 0],
    areas: {
      "log-button": [788, 12, 80, 32],
      "run": [872, 12, 108, 32],
      "canvas": [8, 56, 592, 243],
      "viewer": [607, 56, 465, 243],
      "gantt": [8, 306, 592, 142],
      "inspector": [607, 306, 465, 142],
      "log-panel": [8, 455, 1064, 257],
      "log-stream": [694, 460, 105, 22],
      "log-details": [805, 460, 52, 22],
      "log-share": [869, 460, 110, 22],
      "log-clear": [985, 460, 44, 22],
      "log-close": [1041, 460, 24, 22],
      "log-filters": [17, 490, 1047, 22],
      "log-rows": [9, 519, 635, 192],
      "log-text": [648, 519, 423, 192]
    }
  },
  "image": {
    size: [1240, 780],
    at: [0, 0],
    areas: {
      "add-node": [517, 93, 75, 24],
      "method": [780, 140, 442, 46],
      "brand": [44, 12, 58, 32],
      "canvas": [9, 123, 753, 350],
      "close-canvas": [733, 61, 23, 22],
      "close-gantt": [733, 486, 23, 22],
      "close-inspector": [1202, 61, 23, 22],
      "close-viewer": [1202, 486, 23, 22],
      "divider-columns": [763, 56, 7, 716],
      "divider-rows": [8, 474, 1224, 7],
      "file": [114, 12, 75, 32],
      "fit-graph": [681, 436, 68, 24],
      "gantt-queue": [592, 552, 78, 114],
      "gantt-rows": [18, 551, 735, 211],
      "gantt-run": [670, 552, 82, 114],
      "gantt-state": [119, 552, 96, 114],
      "gantt-step": [19, 552, 100, 114],
      "gantt-timeline": [215, 552, 377, 114],
      "graph-menu": [193, 12, 162, 32],
      "image-details": [781, 747, 440, 16],
      "image-open": [781, 520, 82, 24],
      "image-preview": [781, 572, 440, 169],
      "image-sample": [869, 520, 75, 24],
      "input-background": [780, 293, 442, 46],
      "input-mask": [780, 241, 442, 46],
      "inspector-report": [780, 345, 442, 48],
      "inspector-title": [780, 96, 442, 16],
      "mode": [367, 12, 62, 32],
      "node-blur": [506, 151, 192, 81],
      "node-contours": [506, 324, 192, 102],
      "node-grayscale": [276, 151, 192, 81],
      "node-source": [45, 151, 192, 81],
      "node-threshold": [276, 324, 192, 81],
      "panel-canvas": [8, 56, 755, 418],
      "panel-gantt": [8, 481, 755, 291],
      "panel-inspector": [770, 56, 462, 418],
      "panel-viewer": [770, 481, 462, 291],
      "param-minimum-area": [780, 192, 442, 43],
      "port-blur-in0": [497, 202, 18, 18],
      "port-blur-in1": [497, 223, 18, 18],
      "port-blur-out0": [689, 202, 18, 18],
      "port-blur-out1": [689, 223, 18, 18],
      "port-contours-in0": [497, 375, 18, 18],
      "port-contours-in1": [497, 396, 18, 18],
      "port-contours-out0": [689, 375, 18, 18],
      "port-contours-out1": [689, 396, 18, 18],
      "port-grayscale-in0": [267, 202, 18, 18],
      "port-grayscale-in1": [267, 223, 18, 18],
      "port-grayscale-out0": [458, 202, 18, 18],
      "port-grayscale-out1": [458, 223, 18, 18],
      "port-source-in0": [36, 202, 18, 18],
      "port-source-in1": [36, 223, 18, 18],
      "port-source-out0": [228, 202, 18, 18],
      "port-source-out1": [228, 223, 18, 18],
      "port-threshold-in0": [267, 375, 18, 18],
      "port-threshold-in1": [267, 396, 18, 18],
      "port-threshold-out0": [458, 375, 18, 18],
      "port-threshold-out1": [458, 396, 18, 18],
      "redo": [679, 93, 75, 24],
      "remove-node": [780, 399, 442, 24],
      "run": [1037, 12, 108, 32],
      "run-settings": [1149, 12, 75, 32],
      "selector-canvas": [19, 60, 708, 24],
      "selector-gantt": [19, 485, 708, 24],
      "selector-inspector": [781, 60, 415, 24],
      "selector-viewer": [781, 485, 415, 24],
      "status": [825, 12, 200, 32],
      "step-chooser": [17, 93, 494, 24],
      "timeline-fit": [678, 521, 75, 24],
      "timeline-in": [597, 521, 75, 24],
      "timeline-legend": [18, 521, 144, 24],
      "timeline-out": [516, 521, 75, 24],
      "undo": [598, 93, 75, 24],
      "viewed-port": [781, 550, 440, 16],
      "wire-blur-threshold": [276, 202, 422, 191],
      "wire-grayscale-blur": [467, 202, 39, 18],
      "wire-source-contours": [237, 202, 269, 191],
      "wire-source-grayscale": [237, 202, 39, 18],
      "wire-threshold-contours": [467, 375, 39, 18],
      "zoom-in": [655, 437, 22, 22],
      "zoom-label": [621, 436, 30, 24],
      "zoom-out": [595, 437, 22, 22]
    }
  },
  "use": {
    size: [1240, 780],
    at: [0, 0],
    areas: {
      "brand": [44, 12, 58, 32],
      "file": [114, 12, 75, 32],
      "graph-menu": [193, 12, 174, 32],
      "mode": [379, 12, 62, 32],
      "panel-viewer": [421, 56, 811, 716],
      "run": [1037, 12, 108, 32],
      "run-settings": [1149, 12, 75, 32],
      "status": [825, 12, 200, 32],
      "use-controls": [23, 151, 376, 106],
      "use-output": [23, 263, 376, 46],
      "use-panel": [8, 56, 406, 716],
      "use-progress": [23, 379, 376, 16],
      "use-redo": [104, 409, 75, 24],
      "use-result": [23, 323, 376, 50],
      "use-tool": [23, 99, 376, 46],
      "use-undo": [23, 409, 75, 24],
      "viewed-port": [432, 87, 789, 16],
      "viewer-value": [432, 109, 789, 654]
    }
  },
  "create-component": {
    size: [620, 520],
    at: [310, 130],
    areas: {
      "component-cancel": [534, 485, 75, 24],
      "component-note": [11, 447, 598, 32],
      "component-ok": [453, 485, 75, 24],
      "component-steps": [11, 60, 598, 140],
      "component-tab-controls": [135, 206, 69, 24],
      "component-tab-inputs": [11, 206, 57, 24],
      "component-tab-outputs": [68, 206, 67, 24],
      "component-table": [13, 231, 592, 206],
      "component-title": [11, 11, 598, 43]
    }
  },
  "run-settings": {
    size: [189, 154],
    at: [1035, 48],
    areas: {
      "execution-mode": [80, 17, 92, 32],
      "live-updates": [17, 105, 155, 32],
      "threads": [80, 61, 92, 32]
    }
  },
  "menu-file": {
    size: [195, 102],
    at: [114, 44],
    areas: {
      "export-diagnostics": [3, 75, 188, 24],
      "export-workspace-json": [3, 51, 188, 24],
      "open": [3, 3, 188, 24],
      "save-project": [3, 27, 188, 24]
    }
  },
  "menu-graph": {
    size: [142, 138],
    at: [193, 44],
    areas: {
      "components": [3, 111, 135, 24],
      "new-graph": [3, 33, 135, 24],
      "remove-graph": [3, 57, 135, 24],
      "switch-graph": [3, 3, 135, 24],
      "workflows": [3, 87, 135, 24]
    }
  },
  "menu-switch-graph": {
    size: [134, 30],
    at: [330, 47],
    areas: {
      "number-scale": [3, 3, 127, 24]
    }
  },
  "menu-workflows": {
    size: [172, 108],
    at: [330, 131],
    areas: {
      "export-graph-json": [3, 81, 165, 24],
      "image-contours": [3, 3, 165, 24],
      "import-graph-json": [3, 57, 165, 24],
      "number-scale": [3, 27, 165, 24]
    }
  },
  "menu-components": {
    size: [212, 204],
    at: [330, 155],
    areas: {
      "create-component": [3, 3, 205, 24],
      "edit-a-copy-of-selected": [3, 99, 205, 24],
      "expand-selected-component": [3, 51, 205, 24],
      "export-component": [3, 177, 205, 24],
      "import-component": [3, 153, 205, 24],
      "insert": [3, 27, 205, 24],
      "remove-from-library": [3, 129, 205, 24],
      "update-selected-from-library": [3, 75, 205, 24]
    }
  },
  "menu-node": {
    size: [134, 60],
    at: [555, 229],
    areas: {
      "remove-node": [3, 33, 127, 24],
      "view-port": [3, 3, 127, 24]
    }
  },
  "menu-view-port": {
    size: [116, 54],
    at: [684, 232],
    areas: {
      "inputs": [3, 27, 109, 24],
      "outputs": [3, 3, 109, 24]
    }
  },
  "menu-view-port-outputs": {
    size: [103, 30],
    at: [795, 235],
    areas: {
      "number": [3, 3, 96, 24]
    }
  },
  "menu-view-port-inputs": {
    size: [103, 30],
    at: [795, 259],
    areas: {
      "number": [3, 3, 96, 24]
    }
  },
  "menu-canvas": {
    size: [146, 174],
    at: [159, 343],
    areas: {
      "blur": [3, 3, 139, 24],
      "detect-contours": [3, 27, 139, 24],
      "grayscale": [3, 51, 139, 24],
      "image-source": [3, 75, 139, 24],
      "number-source": [3, 147, 139, 24],
      "scale-number": [3, 123, 139, 24],
      "threshold": [3, 99, 139, 24]
    }
  }
};
