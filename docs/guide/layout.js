// Where each control is in the screenshots, measured in the running app.
// size: the picture in app pixels. at: its corner in the main window, for menus and dialogs.
// areas: x, y, width and height of each control inside its own picture.
// Replace these values together with the files in images/.
window.GUIDE_LAYOUT = {
  "build": {
    size: [1240, 780],
    at: [0, 0],
    areas: {
      "add-node": [517, 95, 75, 24],
      "brand": [44, 12, 66, 32],
      "canvas": [9, 125, 753, 348],
      "close-canvas": [731, 62, 23, 22],
      "close-gantt": [731, 487, 23, 22],
      "close-inspector": [1200, 62, 23, 22],
      "close-viewer": [1200, 487, 23, 22],
      "divider-columns": [763, 56, 7, 716],
      "divider-rows": [8, 474, 1224, 7],
      "file": [114, 12, 75, 32],
      "fit-graph": [674, 436, 75, 24],
      "gantt-queue": [596, 554, 78, 60],
      "gantt-rows": [18, 553, 735, 209],
      "gantt-run": [674, 554, 78, 60],
      "gantt-state": [72, 554, 92, 60],
      "gantt-step": [19, 554, 53, 60],
      "gantt-timeline": [164, 554, 432, 60],
      "graph-menu": [193, 12, 150, 32],
      "input-number": [780, 243, 442, 46],
      "inspector-report": [780, 295, 442, 16],
      "inspector-title": [780, 98, 442, 16],
      "log-button": [958, 12, 75, 32],
      "method": [780, 142, 442, 46],
      "mode": [355, 12, 62, 32],
      "node-scale": [447, 195, 226, 95],
      "node-source": [99, 195, 226, 95],
      "panel-canvas": [8, 56, 755, 418],
      "panel-gantt": [8, 481, 755, 291],
      "panel-inspector": [770, 56, 462, 418],
      "panel-viewer": [770, 481, 462, 291],
      "param-factor": [780, 194, 442, 43],
      "port-scale-in0": [438, 256, 18, 18],
      "port-scale-out0": [664, 256, 18, 18],
      "port-source-out0": [316, 256, 18, 18],
      "redo": [679, 95, 75, 24],
      "remove-node": [780, 317, 442, 24],
      "run": [1037, 12, 108, 32],
      "run-settings": [1149, 12, 75, 32],
      "selector-canvas": [17, 61, 708, 24],
      "selector-gantt": [17, 486, 708, 24],
      "selector-inspector": [779, 61, 415, 24],
      "selector-viewer": [779, 486, 415, 24],
      "status": [746, 12, 200, 32],
      "step-chooser": [17, 95, 494, 24],
      "timeline-fit": [678, 523, 75, 24],
      "timeline-in": [597, 523, 75, 24],
      "timeline-legend": [18, 523, 492, 24],
      "timeline-out": [516, 523, 75, 24],
      "undo": [598, 95, 75, 24],
      "viewed-port": [779, 522, 444, 16],
      "viewer-value": [779, 544, 444, 219],
      "wire-source-scale": [324, 256, 123, 18],
      "zoom-in": [648, 437, 22, 22],
      "zoom-label": [614, 436, 30, 24],
      "zoom-out": [588, 437, 22, 22]
    }
  },
  "log": {
    size: [1080, 720],
    at: [0, 0],
    areas: {
      "canvas": [8, 56, 592, 241],
      "gantt": [8, 304, 592, 141],
      "inspector": [607, 304, 465, 141],
      "log-button": [798, 12, 75, 32],
      "log-clear": [988, 457, 40, 22],
      "log-close": [1040, 457, 23, 22],
      "log-details": [818, 457, 49, 22],
      "log-filters": [17, 489, 1046, 24],
      "log-panel": [8, 452, 1064, 260],
      "log-rows": [9, 519, 634, 192],
      "log-share": [879, 457, 103, 22],
      "log-stream": [714, 457, 98, 22],
      "log-text": [648, 519, 423, 192],
      "run": [877, 12, 108, 32],
      "viewer": [607, 56, 465, 241]
    }
  },
  "image": {
    size: [1240, 780],
    at: [0, 0],
    areas: {
      "add-node": [517, 95, 75, 24],
      "brand": [44, 12, 66, 32],
      "canvas": [9, 125, 753, 348],
      "close-canvas": [731, 62, 23, 22],
      "close-gantt": [731, 487, 23, 22],
      "close-inspector": [1200, 62, 23, 22],
      "close-viewer": [1200, 487, 23, 22],
      "divider-columns": [763, 56, 7, 716],
      "divider-rows": [8, 474, 1224, 7],
      "file": [114, 12, 75, 32],
      "fit-graph": [674, 436, 75, 24],
      "gantt-queue": [596, 554, 78, 114],
      "gantt-rows": [18, 553, 735, 209],
      "gantt-run": [674, 554, 78, 114],
      "gantt-state": [87, 554, 92, 114],
      "gantt-step": [19, 554, 68, 114],
      "gantt-timeline": [179, 554, 417, 114],
      "graph-menu": [193, 12, 162, 32],
      "image-details": [779, 747, 444, 16],
      "image-open": [779, 522, 82, 24],
      "image-preview": [779, 574, 444, 167],
      "image-sample": [867, 522, 75, 24],
      "input-background": [780, 295, 442, 46],
      "input-mask": [780, 243, 442, 46],
      "inspector-report": [780, 347, 442, 48],
      "inspector-title": [780, 98, 442, 16],
      "log-button": [958, 12, 75, 32],
      "method": [780, 142, 442, 46],
      "mode": [367, 12, 62, 32],
      "node-blur": [506, 153, 192, 81],
      "node-contours": [506, 326, 192, 102],
      "node-grayscale": [276, 153, 192, 81],
      "node-source": [45, 153, 192, 81],
      "node-threshold": [276, 326, 192, 81],
      "panel-canvas": [8, 56, 755, 418],
      "panel-gantt": [8, 481, 755, 291],
      "panel-inspector": [770, 56, 462, 418],
      "panel-viewer": [770, 481, 462, 291],
      "param-minimum-area": [780, 194, 442, 43],
      "port-blur-in0": [497, 204, 18, 18],
      "port-blur-out0": [689, 204, 18, 18],
      "port-contours-in0": [497, 377, 18, 18],
      "port-contours-in1": [497, 398, 18, 18],
      "port-contours-out0": [689, 377, 18, 18],
      "port-grayscale-in0": [267, 204, 18, 18],
      "port-grayscale-out0": [458, 204, 18, 18],
      "port-source-out0": [228, 204, 18, 18],
      "port-threshold-in0": [267, 377, 18, 18],
      "port-threshold-out0": [458, 377, 18, 18],
      "redo": [679, 95, 75, 24],
      "remove-node": [780, 401, 442, 24],
      "run": [1037, 12, 108, 32],
      "run-settings": [1149, 12, 75, 32],
      "selector-canvas": [17, 61, 708, 24],
      "selector-gantt": [17, 486, 708, 24],
      "selector-inspector": [779, 61, 415, 24],
      "selector-viewer": [779, 486, 415, 24],
      "status": [746, 12, 200, 32],
      "step-chooser": [17, 95, 494, 24],
      "timeline-fit": [678, 523, 75, 24],
      "timeline-in": [597, 523, 75, 24],
      "timeline-legend": [18, 523, 492, 24],
      "timeline-out": [516, 523, 75, 24],
      "undo": [598, 95, 75, 24],
      "viewed-port": [779, 552, 444, 16],
      "wire-blur-threshold": [245, 212, 483, 175],
      "wire-grayscale-blur": [467, 203, 40, 18],
      "wire-source-contours": [236, 212, 271, 196],
      "wire-source-grayscale": [236, 203, 40, 18],
      "wire-threshold-contours": [467, 377, 40, 18],
      "zoom-in": [648, 437, 22, 22],
      "zoom-label": [614, 436, 30, 24],
      "zoom-out": [588, 437, 22, 22]
    }
  },
  "use": {
    size: [1240, 780],
    at: [0, 0],
    areas: {
      "brand": [44, 12, 66, 32],
      "file": [114, 12, 75, 32],
      "graph-menu": [193, 12, 174, 32],
      "log-button": [958, 12, 75, 32],
      "mode": [379, 12, 62, 32],
      "panel-viewer": [421, 56, 811, 716],
      "run": [1037, 12, 108, 32],
      "run-settings": [1149, 12, 75, 32],
      "status": [746, 12, 200, 32],
      "use-controls": [25, 149, 372, 104],
      "use-output": [25, 259, 372, 46],
      "use-panel": [8, 56, 406, 716],
      "use-progress": [25, 375, 372, 16],
      "use-redo": [106, 405, 75, 24],
      "use-result": [25, 319, 372, 50],
      "use-tool": [25, 97, 372, 46],
      "use-undo": [25, 405, 75, 24],
      "viewed-port": [430, 89, 793, 16],
      "viewer-value": [430, 111, 793, 652]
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
    size: [185, 146],
    at: [1039, 48],
    areas: {
      "execution-mode": [76, 17, 92, 32],
      "live-updates": [17, 97, 151, 32],
      "threads": [76, 57, 92, 32]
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
