// Where each control is in the screenshots, measured in the running app.
// size: the picture in app pixels. at: its corner in the main window, for menus and dialogs.
// areas: x, y, width and height of each control inside its own picture.
// Replace these values together with the files in images/.
window.GUIDE_LAYOUT = {
  "build": {
    size: [1240, 780],
    at: [0, 0],
    areas: {
      "add-node": [485, 98, 81, 26],
      "canvas": [10, 130, 738, 335],
      "close-canvas": [714, 63, 26, 24],
      "close-gantt": [714, 481, 26, 24],
      "close-inspector": [1196, 63, 26, 24],
      "close-viewer": [1196, 481, 26, 24],
      "divider-columns": [750, 56, 7, 716],
      "divider-rows": [8, 467, 1224, 7],
      "file": [8, 12, 58, 32],
      "fit-graph": [653, 425, 81, 26],
      "gantt-queue": [581, 543, 78, 60],
      "gantt-rows": [19, 541, 720, 220],
      "gantt-run": [659, 543, 78, 60],
      "gantt-state": [74, 543, 92, 60],
      "gantt-step": [21, 543, 53, 60],
      "gantt-timeline": [166, 543, 415, 60],
      "graph-menu": [72, 12, 154, 32],
      "input-number": [768, 253, 453, 48],
      "inspector-report": [768, 307, 453, 16],
      "inspector-title": [768, 101, 453, 16],
      "log-button": [955, 12, 44, 32],
      "method": [768, 145, 453, 48],
      "mode": [232, 12, 71, 32],
      "node-scale": [447, 187, 218, 93],
      "node-source": [98, 187, 217, 93],
      "panel-canvas": [8, 56, 741, 410],
      "panel-gantt": [8, 475, 741, 297],
      "panel-inspector": [758, 56, 474, 410],
      "panel-viewer": [758, 475, 474, 297],
      "param-factor": [768, 199, 453, 48],
      "port-scale-in0": [439, 247, 17, 17],
      "port-scale-out0": [656, 247, 17, 17],
      "port-source-out0": [307, 247, 17, 17],
      "redo": [659, 98, 81, 26],
      "remove-node": [768, 329, 453, 26],
      "run": [1101, 12, 131, 32],
      "run-settings": [1005, 12, 90, 32],
      "selector-canvas": [18, 62, 690, 26],
      "selector-gantt": [18, 480, 690, 26],
      "selector-inspector": [767, 62, 423, 26],
      "selector-viewer": [767, 480, 423, 26],
      "status": [801, 12, 133, 32],
      "step-chooser": [18, 98, 461, 26],
      "timeline-legend": [19, 519, 150, 16],
      "undo": [572, 98, 81, 26],
      "viewed-port": [767, 518, 455, 16],
      "viewer-value": [767, 540, 455, 222],
      "wire-source-scale": [322, 248, 116, 15],
      "zoom-in": [624, 428, 25, 20],
      "zoom-label": [590, 425, 30, 26],
      "zoom-out": [561, 428, 25, 20]
    }
  },
  "log": {
    size: [1080, 720],
    at: [0, 0],
    areas: {
      "canvas": [8, 56, 591, 237],
      "gantt": [8, 301, 591, 138],
      "inspector": [608, 301, 464, 138],
      "log-button": [795, 12, 44, 32],
      "log-clear": [981, 454, 43, 20],
      "log-close": [1036, 452, 26, 24],
      "log-details": [802, 454, 52, 20],
      "log-filters": [18, 486, 1044, 26],
      "log-panel": [8, 446, 1064, 266],
      "log-rows": [10, 518, 633, 192],
      "log-share": [866, 454, 109, 20],
      "log-stream": [692, 454, 104, 20],
      "log-text": [648, 518, 422, 192],
      "run": [941, 12, 131, 32],
      "viewer": [608, 56, 464, 237]
    }
  },
  "image": {
    size: [1240, 780],
    at: [0, 0],
    areas: {
      "add-node": [485, 98, 81, 26],
      "canvas": [10, 130, 738, 335],
      "close-canvas": [714, 63, 26, 24],
      "close-gantt": [714, 481, 26, 24],
      "close-inspector": [1196, 63, 26, 24],
      "close-viewer": [1196, 481, 26, 24],
      "divider-columns": [750, 56, 7, 716],
      "divider-rows": [8, 467, 1224, 7],
      "file": [8, 12, 58, 32],
      "fit-graph": [653, 425, 81, 26],
      "gantt-queue": [581, 543, 78, 114],
      "gantt-rows": [19, 541, 720, 220],
      "gantt-run": [659, 543, 78, 114],
      "gantt-state": [89, 543, 92, 114],
      "gantt-step": [21, 543, 68, 114],
      "gantt-timeline": [181, 543, 400, 114],
      "graph-menu": [72, 12, 166, 32],
      "image-details": [767, 746, 455, 16],
      "image-open": [767, 518, 90, 26],
      "image-preview": [861, 572, 268, 168],
      "image-sample": [863, 518, 81, 26],
      "input-background": [768, 307, 453, 48],
      "input-mask": [768, 253, 453, 48],
      "inspector-report": [768, 361, 453, 48],
      "inspector-title": [768, 101, 453, 16],
      "log-button": [955, 12, 44, 32],
      "method": [768, 145, 453, 48],
      "mode": [244, 12, 71, 32],
      "node-blur": [532, 179, 181, 77],
      "node-contours": [532, 350, 181, 96],
      "node-grayscale": [284, 179, 181, 77],
      "node-source": [35, 179, 181, 77],
      "node-threshold": [284, 350, 181, 77],
      "panel-canvas": [8, 56, 741, 410],
      "panel-gantt": [8, 475, 741, 297],
      "panel-inspector": [758, 56, 474, 410],
      "panel-viewer": [758, 475, 474, 297],
      "param-minimum-area": [768, 199, 453, 48],
      "port-blur-in0": [524, 228, 16, 16],
      "port-blur-out0": [705, 228, 16, 16],
      "port-contours-in0": [524, 400, 16, 16],
      "port-contours-in1": [524, 420, 16, 16],
      "port-contours-out0": [705, 400, 16, 16],
      "port-grayscale-in0": [276, 228, 16, 16],
      "port-grayscale-out0": [457, 228, 16, 16],
      "port-source-out0": [208, 228, 16, 16],
      "port-threshold-in0": [276, 400, 16, 16],
      "port-threshold-out0": [457, 400, 16, 16],
      "redo": [659, 98, 81, 26],
      "remove-node": [768, 415, 453, 26],
      "run": [1101, 12, 131, 32],
      "run-settings": [1005, 12, 90, 32],
      "selector-canvas": [18, 62, 690, 26],
      "selector-gantt": [18, 480, 690, 26],
      "selector-inspector": [767, 62, 423, 26],
      "selector-viewer": [767, 480, 423, 26],
      "status": [801, 12, 133, 32],
      "step-chooser": [18, 98, 461, 26],
      "timeline-legend": [19, 519, 150, 16],
      "undo": [572, 98, 81, 26],
      "viewed-port": [767, 550, 455, 16],
      "wire-blur-threshold": [291, 241, 436, 140],
      "wire-grayscale-blur": [472, 229, 53, 15],
      "wire-source-contours": [221, 243, 302, 176],
      "wire-source-grayscale": [222, 229, 56, 15],
      "wire-threshold-contours": [472, 401, 53, 15],
      "zoom-in": [624, 428, 25, 20],
      "zoom-label": [597, 425, 23, 26],
      "zoom-out": [568, 428, 25, 20]
    }
  },
  "use": {
    size: [1240, 780],
    at: [0, 0],
    areas: {
      "file": [8, 12, 58, 32],
      "graph-menu": [72, 12, 178, 32],
      "log-button": [955, 12, 44, 32],
      "mode": [256, 12, 71, 32],
      "panel-viewer": [421, 56, 811, 716],
      "run": [1101, 12, 131, 32],
      "run-settings": [1005, 12, 90, 32],
      "status": [801, 12, 133, 32],
      "use-controls": [26, 158, 370, 102],
      "use-output": [26, 272, 370, 48],
      "use-panel": [8, 56, 406, 716],
      "use-progress": [26, 390, 370, 16],
      "use-redo": [113, 420, 81, 26],
      "use-result": [26, 334, 370, 50],
      "use-tool": [26, 98, 370, 48],
      "use-undo": [26, 420, 81, 26],
      "viewed-port": [431, 90, 791, 16],
      "viewer-value": [431, 112, 791, 650]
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
    size: [196, 148],
    at: [899, 48],
    areas: {
      "execution-mode": [77, 18, 101, 32],
      "live-updates": [18, 98, 160, 32],
      "threads": [77, 58, 101, 32]
    }
  },
  "menu-file": {
    size: [157, 102],
    at: [8, 44],
    areas: {
      "export-diagnostics": [3, 75, 150, 24],
      "export-workspace-json": [3, 51, 150, 24],
      "open": [3, 3, 150, 24],
      "save-project": [3, 27, 150, 24]
    }
  },
  "menu-graph": {
    size: [108, 132],
    at: [72, 44],
    areas: {
      "components": [3, 105, 101, 24],
      "new-graph": [3, 30, 101, 24],
      "remove-graph": [3, 54, 101, 24],
      "switch-graph": [3, 3, 101, 24],
      "workflows": [3, 81, 101, 24]
    }
  },
  "menu-switch-graph": {
    size: [134, 30],
    at: [175, 47],
    areas: {
      "number-scale": [3, 3, 127, 24]
    }
  },
  "menu-workflows": {
    size: [172, 108],
    at: [175, 125],
    areas: {
      "export-graph-json": [3, 81, 165, 24],
      "image-contours": [3, 3, 165, 24],
      "import-graph-json": [3, 57, 165, 24],
      "number-scale": [3, 27, 165, 24]
    }
  },
  "menu-components": {
    size: [212, 204],
    at: [175, 149],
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
