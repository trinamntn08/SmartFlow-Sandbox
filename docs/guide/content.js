// All the text of the guide. The page code is in guide.js and the positions are in layout.js.
//
// screens   the app windows. spots lists what can be clicked: [topic, area in layout.js, ...more areas].
// overlays  menus and dialogs. parent is the menu they open from.
// topics    one explanation each. Optional fields:
//             opens    the overlay shown with the topic
//             context  the topic shown by a right click
//             do       what the user can do, one line each
//             keys     [keys, what they do]
//             see      related topics
// tour      the steps of the first run.
window.GUIDE_CONTENT = {
  screens: {
    build: {
      title: 'Build a graph',
      alt: 'SmartFlow in Build mode with a two-step graph, the Step inspector, the Execution Gantt and the result 21 in Viewer',
      spots: [
        ['file', 'file'],
        ['graph-menu', 'graph-menu'],
        ['mode', 'mode'],
        ['status', 'status'],
        ['run', 'run'],
        ['run-settings', 'run-settings'],
        ['graph-panel', 'panel-canvas'],
        ['panel-selector', 'selector-canvas', 'selector-inspector', 'selector-gantt', 'selector-viewer'],
        ['panel-close', 'close-canvas', 'close-inspector', 'close-gantt', 'close-viewer'],
        ['step-chooser', 'step-chooser'],
        ['add-node', 'add-node'],
        ['undo-redo', 'undo', 'redo'],
        ['canvas', 'canvas'],
        ['node', 'node-source', 'node-scale'],
        ['output-port', 'port-source-out0', 'port-scale-out0'],
        ['input-port', 'port-scale-in0'],
        ['wire', 'wire-source-scale'],
        ['zoom', 'zoom-out', 'zoom-label', 'zoom-in'],
        ['fit-graph', 'fit-graph'],
        ['divider', 'divider-columns', 'divider-rows'],
        ['inspector', 'panel-inspector'],
        ['inspector-title', 'inspector-title'],
        ['method', 'method'],
        ['parameter', 'param-factor'],
        ['input-choice', 'input-number'],
        ['step-report', 'inspector-report'],
        ['remove-node', 'remove-node'],
        ['gantt', 'panel-gantt'],
        ['timeline-legend', 'timeline-legend'],
        ['timeline-zoom', 'timeline-out', 'timeline-in'],
        ['timeline-fit', 'timeline-fit'],
        ['gantt-step', 'gantt-step'],
        ['gantt-state', 'gantt-state'],
        ['gantt-timeline', 'gantt-timeline'],
        ['gantt-queue', 'gantt-queue'],
        ['gantt-run', 'gantt-run'],
        ['viewer', 'panel-viewer'],
        ['viewed-port', 'viewed-port'],
        ['viewer-value', 'viewer-value']
      ]
    },
    log: {
      title: 'Inspect the Log',
      alt: 'Number scale after a run. The selected Log entry for scale matches the blue node and Gantt row. Viewer shows 21.',
      spots: [
        ['log-panel', 'log-button', 'log-panel', 'log-close'],
        ['run', 'run'],
        ['canvas', 'canvas'],
        ['viewer', 'viewer'],
        ['gantt', 'gantt'],
        ['inspector', 'inspector'],
        ['log-stream', 'log-stream'],
        ['log-details', 'log-details', 'log-text'],
        ['log-share', 'log-share'],
        ['log-clear', 'log-clear'],
        ['log-filters', 'log-filters'],
        ['log-rows', 'log-rows']
      ]
    },
    image: {
      title: 'Process an image',
      alt: 'SmartFlow with the five-step image contours graph and three outlined shapes in Viewer',
      spots: [
        ['file', 'file'],
        ['graph-menu', 'graph-menu'],
        ['mode', 'mode'],
        ['status', 'status'],
        ['run', 'run'],
        ['run-settings', 'run-settings'],
        ['canvas', 'canvas'],
        ['step-image-source', 'node-source'],
        ['step-grayscale', 'node-grayscale'],
        ['step-blur', 'node-blur'],
        ['step-threshold', 'node-threshold'],
        ['step-contours', 'node-contours'],
        ['inspector', 'panel-inspector'],
        ['method', 'method'],
        ['parameter', 'param-minimum-area'],
        ['input-choice', 'input-background', 'input-mask'],
        ['step-report', 'inspector-report'],
        ['gantt', 'panel-gantt'],
        ['gantt-timeline', 'gantt-timeline'],
        ['viewer', 'panel-viewer'],
        ['image-open', 'image-open'],
        ['image-sample', 'image-sample'],
        ['viewed-port', 'viewed-port'],
        ['image-preview', 'image-preview', 'image-details']
      ]
    },
    use: {
      title: 'Use a component',
      alt: 'SmartFlow in Use mode with the controls of the Scale twice component and the result 42 in Viewer',
      spots: [
        ['file', 'file'],
        ['graph-menu', 'graph-menu'],
        ['mode', 'mode'],
        ['status', 'status'],
        ['run', 'run'],
        ['run-settings', 'run-settings'],
        ['use-panel', 'use-panel'],
        ['use-tool', 'use-tool'],
        ['use-controls', 'use-controls'],
        ['use-output', 'use-output'],
        ['use-result', 'use-result'],
        ['use-progress', 'use-progress'],
        ['undo-redo', 'use-undo', 'use-redo'],
        ['viewer', 'panel-viewer'],
        ['viewed-port', 'viewed-port'],
        ['viewer-value', 'viewer-value']
      ]
    }
  },

  // Menus and dialogs were pictured over the Build screen.
  overlays: {
    'menu-file': {
      spots: [
        ['open', 'open'],
        ['save-project', 'save-project'],
        ['export-workspace', 'export-workspace-json'],
        ['export-diagnostics', 'export-diagnostics']
      ]
    },
    'menu-graph': {
      spots: [
        ['switch-graph', 'switch-graph'],
        ['new-graph', 'new-graph'],
        ['remove-graph', 'remove-graph'],
        ['workflows', 'workflows'],
        ['components', 'components']
      ]
    },
    'menu-switch-graph': { parent: 'menu-graph', spots: [['graph-choice', 'number-scale']] },
    'menu-workflows': {
      parent: 'menu-graph',
      spots: [
        ['workflow-choice', 'image-contours', 'number-scale'],
        ['import-graph', 'import-graph-json'],
        ['export-graph', 'export-graph-json']
      ]
    },
    'menu-components': {
      parent: 'menu-graph',
      spots: [
        ['component-create', 'create-component'],
        ['component-insert', 'insert'],
        ['component-expand', 'expand-selected-component'],
        ['component-update', 'update-selected-from-library'],
        ['component-copy', 'edit-a-copy-of-selected'],
        ['component-remove', 'remove-from-library'],
        ['component-import', 'import-component'],
        ['component-export', 'export-component']
      ]
    },
    'run-settings': {
      spots: [
        ['execution-mode', 'execution-mode'],
        ['threads', 'threads'],
        ['live-updates', 'live-updates']
      ]
    },
    'menu-node': { spots: [['view-port', 'view-port'], ['remove-node-menu', 'remove-node']] },
    'menu-view-port': { parent: 'menu-node', spots: [['view-outputs', 'outputs'], ['view-inputs', 'inputs']] },
    'menu-view-port-outputs': { parent: 'menu-view-port', spots: [['view-output-choice', 'number']] },
    'menu-view-port-inputs': { parent: 'menu-view-port', spots: [['view-input-choice', 'number']] },
    'menu-canvas': {
      spots: [
        ['step-blur', 'blur'],
        ['step-contours', 'detect-contours'],
        ['step-grayscale', 'grayscale'],
        ['step-image-source', 'image-source'],
        ['step-threshold', 'threshold'],
        ['step-scale-number', 'scale-number'],
        ['step-number-source', 'number-source']
      ]
    },
    'create-component': {
      dialog: true,
      spots: [
        ['dialog-title', 'component-title'],
        ['dialog-steps', 'component-steps'],
        ['dialog-tabs', 'component-tab-inputs', 'component-tab-outputs', 'component-tab-controls'],
        ['dialog-table', 'component-table'],
        ['dialog-buttons', 'component-ok', 'component-cancel']
      ]
    }
  },

  groups: [
    'Toolbar', 'File menu', 'Graph menu', 'Workflows', 'Components', 'Create component dialog', 'Run settings',
    'Panels', 'Pipeline graph', 'Right-click menus', 'Steps', 'Step inspector', 'Execution Gantt', 'Log', 'Viewer', 'Use mode'
  ],

  topics: {
    // Toolbar
    file: {
      group: 'Toolbar', title: 'File', kind: 'Menu', opens: 'menu-file',
      text: 'Opens and saves your work as JSON files.',
      do: ['Use Open… to load a project, a workspace or a single graph.', 'Use Save project… to keep all your graphs and components in one file.'],
      keys: [['Alt+F', 'Open the menu']],
      see: ['open', 'save-project', 'export-workspace', 'export-diagnostics']
    },
    'graph-menu': {
      group: 'Toolbar', title: 'Graph', kind: 'Menu', opens: 'menu-graph',
      text: 'Shows the name of the graph you are working on. A project can hold several graphs, and this menu lets you switch between them.',
      do: ['Load a ready-made example from Workflows.', 'Package steps into one reusable node from Components.'],
      keys: [['Alt+G', 'Open the menu']],
      see: ['switch-graph', 'new-graph', 'workflows', 'components']
    },
    mode: {
      group: 'Toolbar', title: 'Build / Use', kind: 'Selector',
      text: 'Chooses how you work with the graph. Build shows the full editor. Use hides the graph and shows one component as a simple form.',
      do: ['Choose Build to add, wire and edit steps.', 'Choose Use to change a component’s controls and run it.'],
      see: ['use-panel', 'components']
    },
    status: {
      group: 'Toolbar', title: 'Run status', kind: 'Display',
      text: 'Tells you where the current run is. It reads Ready before the first run, counts the finished steps during a run, then says whether the pipeline is complete, failed or cancelled. If you press Run while an earlier run is still stopping, it says that it waits.',
      do: ['If a run fails, select the step marked “failed” to read the reason in Step inspector.'],
      see: ['run', 'step-report', 'gantt-state', 'log-panel']
    },
    run: {
      group: 'Toolbar', title: 'Run pipeline', kind: 'Button',
      text: 'Runs every step of the active graph in the right order. Steps whose settings and inputs have not changed can reuse their earlier result.',
      do: [
        'During a run the button becomes Cancel pipeline. A step that is already working may need a moment to stop.',
        'If the button is greyed out, the graph has a problem. A message above the panels says what to fix.',
        'If a step fails, the steps that need its result are skipped. The other branches still finish.'
      ],
      see: ['status', 'run-settings', 'viewer', 'gantt']
    },
    'run-settings': {
      group: 'Toolbar', title: 'Run settings', kind: 'Button', opens: 'run-settings',
      text: 'Opens a small panel that controls how the pipeline runs.',
      do: ['Close it with Escape or by clicking outside.'],
      keys: [['Alt+S', 'Open the settings']],
      see: ['execution-mode', 'threads', 'live-updates']
    },

    // File menu
    open: {
      group: 'File menu', title: 'Open…', kind: 'Menu item',
      text: 'Loads a JSON file. The effect depends on what the file contains.',
      do: [
        'A project replaces all your graphs and starts a new undo history. Save your work first.',
        'A graph or a workspace replaces only the active graph. Undo brings the old one back.'
      ],
      see: ['save-project', 'import-graph']
    },
    'save-project': {
      group: 'File menu', title: 'Save project…', kind: 'Menu item',
      text: 'Saves everything in one file: all graphs, the component library, and how your panels are arranged.',
      do: ['Use this for work you want to continue later or give to someone else.'],
      see: ['open', 'export-workspace']
    },
    'export-workspace': {
      group: 'File menu', title: 'Export workspace JSON…', kind: 'Menu item',
      text: 'Saves only the active graph, together with its node positions, zoom and panel layout.',
      see: ['export-graph', 'save-project']
    },
    'export-diagnostics': {
      group: 'File menu', title: 'Export run diagnostics…', kind: 'Menu item',
      text: 'Saves a report of the last run, with the state, times and results of each step. It helps when you need to show someone why a run failed.',
      do: ['It is available after a run, once the pipeline has stopped.'],
      see: ['gantt', 'step-report', 'log-share']
    },

    // Graph menu
    'switch-graph': {
      group: 'Graph menu', title: 'Switch graph', kind: 'Submenu', opens: 'menu-switch-graph',
      text: 'Lists every graph in the project. A check mark shows the active one.',
      do: ['Each graph keeps its own undo history.'],
      see: ['new-graph', 'remove-graph']
    },
    'graph-choice': {
      group: 'Graph menu', title: 'A graph in the list', kind: 'Menu item',
      text: 'Makes this graph the active one. All panels and Run pipeline then work on it.',
      see: ['switch-graph', 'new-graph']
    },
    'new-graph': {
      group: 'Graph menu', title: 'New graph…', kind: 'Menu item',
      text: 'Asks for a name and adds a graph with one starter step to the project.',
      do: ['A name can use letters, digits, dots, underscores and hyphens.'],
      see: ['switch-graph', 'step-chooser']
    },
    'remove-graph': {
      group: 'Graph menu', title: 'Remove graph', kind: 'Menu item',
      text: 'Deletes the active graph from the project, after asking you to confirm. This cannot be undone.',
      do: ['It is greyed out when the project has only one graph.'],
      see: ['switch-graph', 'save-project']
    },

    // Workflows
    workflows: {
      group: 'Workflows', title: 'Workflows', kind: 'Submenu', opens: 'menu-workflows',
      text: 'Holds the two built-in examples and the graphs you imported or exported. Loading one is a quick way to start.',
      see: ['workflow-choice', 'import-graph', 'export-graph']
    },
    'workflow-choice': {
      group: 'Workflows', title: 'A ready-made workflow', kind: 'Menu item',
      text: 'Replaces the active graph with this workflow. Number scale multiplies a number. Image contours outlines the shapes in a picture.',
      do: ['Undo brings your previous graph back.'],
      see: ['step-contours', 'undo-redo']
    },
    'import-graph': {
      group: 'Workflows', title: 'Import graph JSON…', kind: 'Menu item',
      text: 'Loads a graph file into the active graph and adds it to this menu under its file name.',
      see: ['open', 'export-graph']
    },
    'export-graph': {
      group: 'Workflows', title: 'Export graph JSON…', kind: 'Menu item',
      text: 'Saves the steps, settings and wires of the active graph, without node positions. The app also adds a new graph to this menu, so you can load it again.',
      see: ['import-graph', 'export-workspace']
    },

    // Components
    components: {
      group: 'Components', title: 'Components', kind: 'Submenu', opens: 'menu-components',
      text: 'A component packs several steps into one reusable node. You choose which inputs, outputs and settings stay visible.',
      do: ['Select a component node first to use Expand, Update or Edit a copy.', 'A component cannot contain another component.'],
      see: ['component-create', 'component-insert', 'use-panel']
    },
    'component-create': {
      group: 'Components', title: 'Create component…', kind: 'Menu item',
      text: 'Opens a dialog where you choose the steps to pack together.',
      see: ['component-dialog', 'component-insert']
    },
    'component-insert': {
      group: 'Components', title: 'Insert', kind: 'Submenu',
      text: 'Adds a component from the project library to the graph.',
      do: ['As one node keeps it as a single block.', 'As separate steps adds its steps one by one, so you can edit them.'],
      see: ['component-create', 'component-import']
    },
    'component-expand': {
      group: 'Components', title: 'Expand selected component', kind: 'Menu item',
      text: 'Replaces the selected component with the steps inside it. Undo packs them again.',
      see: ['component-copy', 'undo-redo']
    },
    'component-update': {
      group: 'Components', title: 'Update selected from library', kind: 'Menu item',
      text: 'Switches the selected component to the newest version in the library. The wires connected to it must still fit.',
      do: ['It is greyed out when no newer version exists.'],
      see: ['component-import']
    },
    'component-copy': {
      group: 'Components', title: 'Edit a copy of selected…', kind: 'Menu item',
      text: 'Opens the steps of the selected component as a new graph. The original component does not change.',
      see: ['component-create', 'switch-graph']
    },
    'component-remove': {
      group: 'Components', title: 'Remove from library', kind: 'Submenu',
      text: 'Deletes a component from the project library, after asking you to confirm. This cannot be undone.',
      do: ['If a graph still uses the component, the app keeps it and tells you which graphs to change.'],
      see: ['component-export']
    },
    'component-import': {
      group: 'Components', title: 'Import component…', kind: 'Menu item',
      text: 'Adds a component from a JSON file to the project library.',
      see: ['component-insert', 'component-export']
    },
    'component-export': {
      group: 'Components', title: 'Export component…', kind: 'Submenu',
      text: 'Saves one component as a JSON file, so you can use it in another project.',
      see: ['component-import']
    },

    // Create component dialog
    'component-dialog': {
      group: 'Create component dialog', title: 'Create component dialog', kind: 'Dialog', opens: 'create-component',
      text: 'Packs the steps you check into one node. Click a part of the dialog to see what it does.',
      do: ['Undo brings the separate steps back. The component stays in the library.'],
      see: ['dialog-title', 'dialog-steps', 'dialog-tabs', 'dialog-table']
    },
    'dialog-title': {
      group: 'Create component dialog', title: 'Title', kind: 'Text field',
      text: 'The name shown on the new node, for example Scale twice.',
      see: ['dialog-steps']
    },
    'dialog-steps': {
      group: 'Create component dialog', title: 'Steps to package', kind: 'List',
      text: 'Check each step that goes into the component. The step selected in the graph is already checked.',
      do: ['Steps that are already components cannot be chosen.'],
      see: ['dialog-tabs']
    },
    'dialog-tabs': {
      group: 'Create component dialog', title: 'Inputs, Outputs, Controls', kind: 'Tabs',
      text: 'Three lists of what the component can show to the outside. Inputs receive values, Outputs give results, and Controls are the settings a user can change.',
      see: ['dialog-table']
    },
    'dialog-table': {
      group: 'Create component dialog', title: 'What to expose', kind: 'Table',
      text: 'Check Expose to make an input, output or setting visible on the component. Change Name to give it a clearer name.',
      do: ['A row connected to a step outside the component is always exposed, so its check box is locked.'],
      see: ['dialog-tabs', 'use-controls']
    },
    'dialog-buttons': {
      group: 'Create component dialog', title: 'OK and Cancel', kind: 'Buttons',
      text: 'OK replaces the checked steps with the new component. Cancel leaves the graph as it is.',
      do: ['If the app refuses, the reason appears above the buttons.'],
      see: ['component-expand']
    },

    // Run settings
    'execution-mode': {
      group: 'Run settings', title: 'Execution', kind: 'Selector',
      text: 'Sequential runs one step at a time. Parallel runs steps at the same time when they do not depend on each other.',
      do: ['Changing this cancels the current run.'],
      see: ['threads', 'gantt-timeline']
    },
    threads: {
      group: 'Run settings', title: 'Threads', kind: 'Number field',
      text: 'How many threads the running steps share in Parallel mode, from 1 to 64. It is greyed out in Sequential mode.',
      do: ['Changing this cancels the current run.'],
      see: ['execution-mode']
    },
    'live-updates': {
      group: 'Run settings', title: 'Live updates', kind: 'Check box',
      text: 'Runs the pipeline again shortly after each change, so the result follows your edits without pressing Run pipeline.',
      see: ['run', 'parameter']
    },

    // Panels
    'panel-selector': {
      group: 'Panels', title: 'Panel selector', kind: 'Selector',
      text: 'The name at the top of each panel is also a list. Choose another name to change what this panel shows.',
      do: ['Choosing a panel that is already open swaps the two.', 'After you close a panel, choose “Add … panel” to bring it back.'],
      see: ['panel-close', 'divider']
    },
    'panel-close': {
      group: 'Panels', title: 'Close panel', kind: 'Button',
      text: 'Hides this panel and gives its space to the others. The last panel cannot be closed.',
      do: ['Bring it back from the selector at the top of any other panel.'],
      see: ['panel-selector']
    },
    divider: {
      group: 'Panels', title: 'Divider', kind: 'Handle',
      text: 'Drag the line between two panels to resize them.',
      keys: [['Arrow keys', 'Move the divider when it has the focus']],
      see: ['panel-selector']
    },

    // Pipeline graph
    'graph-panel': {
      group: 'Pipeline graph', title: 'Pipeline graph', kind: 'Panel',
      text: 'The drawing of your pipeline. Each box is a step, and each wire carries a result from one step to the next.',
      see: ['canvas', 'node', 'wire', 'step-chooser']
    },
    'step-chooser': {
      group: 'Pipeline graph', title: 'Choose a step', kind: 'Selector',
      text: 'Lists every kind of step you can add to the graph.',
      do: ['Pick one, then press Add node.', 'Or right-click an empty place on the canvas to add a step exactly there.'],
      see: ['add-node', 'canvas-menu']
    },
    'add-node': {
      group: 'Pipeline graph', title: 'Add node', kind: 'Button',
      text: 'Adds the step from Choose a step below the selected node. It is greyed out until you pick a step.',
      see: ['step-chooser', 'wire']
    },
    'undo-redo': {
      group: 'Pipeline graph', title: 'Undo and Redo', kind: 'Buttons',
      text: 'Take back your last change to the graph, or apply it again. This covers steps, wires, settings and node positions.',
      do: ['Selecting a node, moving the view and resizing panels are not part of the history.'],
      keys: [['Ctrl+Z', 'Undo'], ['Ctrl+Y', 'Redo']],
      see: ['switch-graph', 'workflow-choice']
    },
    canvas: {
      group: 'Pipeline graph', title: 'Canvas', kind: 'Drawing area', context: 'canvas-menu',
      text: 'The space where you arrange and connect steps.',
      do: ['Drag an empty place to move the view. Turn the mouse wheel to zoom at the pointer.', 'Right-click an empty place to add a step there.'],
      keys: [
        ['Arrow keys', 'Move the view'],
        ['Tab', 'Go to the next node or port'],
        ['Enter', 'Select the node, or start or finish a wire'],
        ['Escape', 'Cancel a drag'],
        ['Delete', 'Remove the selected node']
      ],
      see: ['canvas-menu', 'node', 'zoom']
    },
    node: {
      group: 'Pipeline graph', title: 'Node', kind: 'Step in the graph', context: 'node-menu',
      text: 'One step of the pipeline. The top shows its name and its method. Inputs are on the left and outputs on the right.',
      do: [
        'Click it to see its settings in Step inspector and its result in Viewer.',
        'Drag it to move it. Right-click it for more choices.',
        'After a run, the line at the bottom shows how the step ended: green when it worked, red when it failed, grey when it was skipped or cancelled.'
      ],
      see: ['node-menu', 'output-port', 'input-port', 'inspector']
    },
    'output-port': {
      group: 'Pipeline graph', title: 'Output port', kind: 'Connection point',
      text: 'Where a step gives its result. One output can feed several steps.',
      do: ['Drag from this dot to an input to connect two steps.', 'Or click this dot, then click the input.'],
      see: ['input-port', 'wire']
    },
    'input-port': {
      group: 'Pipeline graph', title: 'Input port', kind: 'Connection point',
      text: 'Where a step receives a value. Each input takes one wire, and the type must match the output.',
      do: ['Drag from a connected input to another input to move the wire.', 'Drop it on an empty place to disconnect it.'],
      see: ['output-port', 'input-choice']
    },
    wire: {
      group: 'Pipeline graph', title: 'Wire', kind: 'Connection',
      text: 'Carries a result from an output to an input. It also sets the order: a step waits until all its inputs are ready.',
      do: ['The wires of the selected node are highlighted.', 'The app refuses a wire that would form a loop or join two different types.'],
      see: ['output-port', 'input-port']
    },
    zoom: {
      group: 'Pipeline graph', title: 'Zoom', kind: 'Buttons',
      text: 'Make the graph smaller or larger, from 25% to 200%. The number shows the current size.',
      do: ['The mouse wheel does the same around the pointer.'],
      see: ['fit-graph']
    },
    'fit-graph': {
      group: 'Pipeline graph', title: 'Fit graph', kind: 'Button',
      text: 'Moves and zooms the view so the whole graph is visible. Use it when you have lost your place.',
      see: ['zoom', 'canvas']
    },

    // Right-click menus
    'node-menu': {
      group: 'Right-click menus', title: 'Right-click a node', kind: 'Menu', opens: 'menu-node',
      text: 'Choose which value Viewer shows, or remove the node.',
      see: ['view-port', 'remove-node-menu']
    },
    'view-port': {
      group: 'Right-click menus', title: 'View port', kind: 'Submenu', opens: 'menu-view-port',
      text: 'Lists the outputs and inputs of this node. Pick one to show its value in Viewer.',
      see: ['view-outputs', 'view-inputs', 'viewer']
    },
    'view-outputs': {
      group: 'Right-click menus', title: 'Outputs', kind: 'Submenu', opens: 'menu-view-port-outputs',
      text: 'The results this node gives. This helps with nodes that have more than one output, such as Detect contours.',
      see: ['step-contours', 'viewed-port']
    },
    'view-inputs': {
      group: 'Right-click menus', title: 'Inputs', kind: 'Submenu', opens: 'menu-view-port-inputs',
      text: 'The values that come into this node. Use it to check what a step really received.',
      see: ['viewed-port']
    },
    'view-output-choice': {
      group: 'Right-click menus', title: 'An output in the list', kind: 'Menu item',
      text: 'Selects the node and shows this output in Viewer. A check mark shows the port you are viewing.',
      see: ['viewer', 'viewed-port']
    },
    'view-input-choice': {
      group: 'Right-click menus', title: 'An input in the list', kind: 'Menu item',
      text: 'Selects the node and shows the value that arrives at this input in Viewer.',
      see: ['viewer', 'viewed-port']
    },
    'remove-node-menu': {
      group: 'Right-click menus', title: 'Remove node', kind: 'Menu item',
      text: 'Deletes the node and its wires. Undo brings them back.',
      keys: [['Delete', 'Remove the selected node']],
      see: ['remove-node', 'undo-redo']
    },
    'canvas-menu': {
      group: 'Right-click menus', title: 'Right-click the canvas', kind: 'Menu', opens: 'menu-canvas',
      text: 'Lists every step you can add. The new node appears where you clicked.',
      do: ['Click a step in the menu to read what it does.'],
      see: ['step-chooser', 'step-scale-number', 'step-contours']
    },

    // Steps
    'step-number-source': {
      group: 'Steps', title: 'Number source', kind: 'Step',
      text: 'Gives a fixed number to the graph. Change Value to send another number.',
      see: ['step-scale-number', 'parameter']
    },
    'step-scale-number': {
      group: 'Steps', title: 'Scale number', kind: 'Step',
      text: 'Multiplies the number it receives by Factor. It has a Python and a C++ method that give the same result.',
      see: ['method', 'parameter']
    },
    'step-image-source': {
      group: 'Steps', title: 'Image source', kind: 'Step',
      text: 'Gives a picture to the graph. It starts with a built-in sample of three shapes.',
      do: ['Use Open image… in Viewer to work on your own picture.'],
      see: ['image-open', 'step-grayscale']
    },
    'step-grayscale': {
      group: 'Steps', title: 'Grayscale', kind: 'Step',
      text: 'Turns the colour picture into shades of grey, so the next steps only compare brightness.',
      see: ['step-blur']
    },
    'step-blur': {
      group: 'Steps', title: 'Blur', kind: 'Step',
      text: 'Softens the picture to remove small specks before the shapes are found.',
      do: ['Radius sets the strength, from 0 to 32 pixels.'],
      see: ['step-threshold', 'parameter']
    },
    'step-threshold': {
      group: 'Steps', title: 'Threshold', kind: 'Step',
      text: 'Makes a black and white mask. Pixels that are bright enough count as part of a shape.',
      do: ['Threshold sets how bright a pixel must be, from 0 to 255.', 'Check Dark foreground when your shapes are darker than the background.'],
      see: ['step-contours', 'parameter']
    },
    'step-contours': {
      group: 'Steps', title: 'Detect contours', kind: 'Step',
      text: 'Finds the shapes in the mask and draws their outlines. It has two outputs: the picture with outlines, and objects, the number of shapes found.',
      do: [
        'Minimum area ignores shapes smaller than this size.',
        'The background input is optional. It is the picture the outlines are drawn on.',
        'To see the count in Viewer, right-click the node and choose View port → Outputs → objects.'
      ],
      see: ['image-preview', 'view-outputs', 'step-report']
    },

    // Step inspector
    inspector: {
      group: 'Step inspector', title: 'Step inspector', kind: 'Panel',
      text: 'Shows the settings of the selected node. Click a node in the graph to change what you see here.',
      see: ['method', 'parameter', 'input-choice', 'step-report']
    },
    'inspector-title': {
      group: 'Step inspector', title: 'Step name', kind: 'Display',
      text: 'The kind of step and its method. The line below is the ID of this node, which the Gantt and the input lists also use.',
      see: ['gantt-step', 'input-choice']
    },
    method: {
      group: 'Step inspector', title: 'Method', kind: 'Selector',
      text: 'Chooses how the step does its work. Scale number can multiply in Python or in C++. The wires stay the same.',
      do: ['Settings with the same name and type keep their value when you switch.'],
      see: ['parameter', 'gantt-run']
    },
    parameter: {
      group: 'Step inspector', title: 'Parameter', kind: 'Setting',
      text: 'A setting of this step, such as Factor, Radius or Minimum area. Each kind of step has its own.',
      do: ['Type a value and press Enter, then run the pipeline again.', 'A message appears below the field if the value is not allowed.'],
      see: ['live-updates', 'run', 'undo-redo']
    },
    'input-choice': {
      group: 'Step inspector', title: 'Input', kind: 'Selector',
      text: 'Shows which output feeds this input. You can wire the step from this list, without dragging on the canvas.',
      do: ['The list offers only outputs that fit.', 'Choose Disconnected to remove the wire.'],
      see: ['input-port', 'wire']
    },
    'step-report': {
      group: 'Step inspector', title: 'Step result', kind: 'Display',
      text: 'Shows how this step ended and what it returned. When a step fails, the error message is here, with the Python traceback if there is one.',
      see: ['viewer', 'gantt-state']
    },
    'remove-node': {
      group: 'Step inspector', title: 'Remove node', kind: 'Button',
      text: 'Deletes the selected step and its wires. A graph always keeps at least one step.',
      keys: [['Delete', 'Same action from the canvas']],
      see: ['undo-redo']
    },

    // Execution Gantt
    gantt: {
      group: 'Execution Gantt', title: 'Execution Gantt', kind: 'Panel',
      text: 'Shows when each step ran and how long it took. Use it to find the slow step.',
      do: ['Click a row to select that step everywhere.', 'It is empty until the first run.'],
      see: ['gantt-timeline', 'gantt-queue', 'gantt-run']
    },
    'timeline-legend': {
      group: 'Execution Gantt', title: 'Ready queue / Execution', kind: 'Legend',
      text: 'Each bar can have two parts. The dotted part is time spent waiting to start. The solid part is time spent working.',
      see: ['gantt-queue', 'gantt-run']
    },
    'timeline-zoom': {
      group: 'Execution Gantt', title: 'Timeline zoom', kind: 'Buttons',
      text: 'Stretch or shrink the time column, up to 8 times. This helps when a very short step is next to a long one.',
      see: ['timeline-fit']
    },
    'timeline-fit': {
      group: 'Execution Gantt', title: 'Fit run', kind: 'Button',
      text: 'Shows the whole run again, from the first step to the last.',
      see: ['timeline-zoom']
    },
    'gantt-step': {
      group: 'Execution Gantt', title: 'Step', kind: 'Column',
      text: 'The ID of each node. For a component, the list shows its inner steps, for example tool / first.',
      see: ['inspector-title', 'components']
    },
    'gantt-state': {
      group: 'Execution Gantt', title: 'State', kind: 'Column',
      text: 'What happened to the step: waiting, ready, running, complete, reused, failed, skipped or cancelled. Reused means an earlier result was still valid.',
      do: ['A running step can also show a percentage.', 'Point at a failed or skipped row to read the reason.'],
      see: ['status', 'step-report']
    },
    'gantt-timeline': {
      group: 'Execution Gantt', title: 'Timeline', kind: 'Column',
      text: 'One bar for each step, from the start of the run on the left to its end on the right. In Parallel mode, bars can overlap.',
      see: ['timeline-legend', 'execution-mode']
    },
    'gantt-queue': {
      group: 'Execution Gantt', title: 'Queue', kind: 'Column',
      text: 'How long the step waited after its inputs were ready. Long waits can mean that all threads were busy.',
      see: ['threads', 'gantt-run']
    },
    'gantt-run': {
      group: 'Execution Gantt', title: 'Run', kind: 'Column',
      text: 'How long the step worked. A Python step takes longer than the same step in C++, because the app starts Python for each run of it.',
      see: ['method', 'gantt-queue']
    },

    // Log
    'log-panel': {
      group: 'Log', title: 'Log', kind: 'Panel',
      text: 'Open Log in Build or Use mode to see runs, step changes and workspace warnings for the active graph. Closing the panel keeps recording.',
      do: ['Drag the divider above Log to resize it.', 'Run Number scale twice and look for “Step reused” on the second run.'],
      see: ['log-rows', 'log-filters', 'log-stream', 'log-clear']
    },
    'log-rows': {
      group: 'Log', title: 'Log entries', kind: 'Table',
      text: 'Time shows when the workspace received each event. Use Execution Gantt for the duration of a step.',
      do: ['In Build mode, double-click a step to select its node in the graph and Gantt. A step inside a component selects the component.'],
      keys: [['Enter', 'Select the node in Build mode'], ['Ctrl+C', 'Copy the selected entry and details']],
      see: ['log-details', 'log-filters', 'gantt']
    },
    'log-filters': {
      group: 'Log', title: 'Search and filter', kind: 'Filters',
      text: 'Search messages, details and IDs. Narrow the results by level, category or run. Selected node follows the current selection.',
      do: ['Choose Error and Step to find a failed operation. Select its row and open Details to read the reason.'],
      see: ['log-details', 'log-share']
    },
    'log-stream': {
      group: 'Log', title: 'Follow and Pause', kind: 'Buttons',
      text: 'Follow scrolls to the newest matching row. Turn it off to read earlier entries. Pause holds new rows back while recording continues.',
      do: ['Choose Resume to show the retained entries again.'],
      see: ['log-filters', 'log-clear']
    },
    'log-details': {
      group: 'Log', title: 'Details', kind: 'Button',
      text: 'Show the selected entry’s local timestamp, IDs and diagnostic text, including a Python traceback when available. Long diagnostics keep the beginning and end.',
      see: ['log-share', 'step-report']
    },
    'log-share': {
      group: 'Log', title: 'Copy and Export', kind: 'Buttons',
      text: 'Copy takes one entry with its details. Export saves all rows that match the current view as UTF-8 text. Check diagnostics for private paths and exception text before sharing.',
      do: ['For the complete last-run report, use Export run diagnostics in the File menu.'],
      see: ['log-filters', 'export-diagnostics']
    },
    'log-clear': {
      group: 'Log', title: 'Clear', kind: 'Button',
      text: 'Clear removes all entries, including filtered rows. The graph and run report stay intact. The workspace keeps the latest 2,000 entries in memory until you switch graphs, load a document or close the workspace.',
      see: ['log-share', 'log-panel']
    },

    // Viewer
    viewer: {
      group: 'Viewer', title: 'Viewer', kind: 'Panel',
      text: 'Shows the result of the selected node: a number, a text or a picture.',
      do: ['Click another node to see its result.', 'A change to the graph clears the result until you run again.'],
      see: ['viewed-port', 'view-port', 'viewer-value']
    },
    'viewed-port': {
      group: 'Viewer', title: 'Port on display', kind: 'Display',
      text: 'Says which node and which port you are looking at. Viewer starts with the first output of the selected node.',
      do: ['Right-click the node and choose View port to see another one.'],
      see: ['view-port']
    },
    'viewer-value': {
      group: 'Viewer', title: 'Result', kind: 'Display',
      text: 'The value from the last run. If there is none yet, this area says what to do.',
      see: ['run', 'viewed-port']
    },
    'image-open': {
      group: 'Viewer', title: 'Open image…', kind: 'Button',
      text: 'Runs the graph on your own picture: PNG, JPEG or BMP, up to 32 MB and 24 megapixels.',
      do: ['Press Run pipeline after you choose a file.', 'Large pictures are scaled down to fit 1024 × 1024 pixels.', 'The app forgets the picture when you close it.'],
      see: ['image-sample', 'step-image-source']
    },
    'image-sample': {
      group: 'Viewer', title: 'Use sample', kind: 'Button',
      text: 'Goes back to the built-in picture with three shapes. It is greyed out while the sample is in use.',
      see: ['image-open']
    },
    'image-preview': {
      group: 'Viewer', title: 'Image result', kind: 'Display',
      text: 'The picture made by the selected step, with its size below. Select each node in turn to follow the picture through the graph.',
      see: ['step-contours', 'viewed-port']
    },

    // Use mode
    'use-panel': {
      group: 'Use mode', title: 'Use panel', kind: 'Panel',
      text: 'Shows one component as a simple form, without the graph. Someone can run your pipeline here without knowing how it is wired.',
      do: ['Your graph needs at least one component. Create it in Build mode.'],
      see: ['components', 'use-tool', 'mode']
    },
    'use-tool': {
      group: 'Use mode', title: 'Tool', kind: 'Selector',
      text: 'Chooses which component of the graph to use.',
      see: ['use-controls', 'use-output']
    },
    'use-controls': {
      group: 'Use mode', title: 'Controls', kind: 'Settings',
      text: 'The settings that were exposed when the component was created. Change a value, press Enter, then run the pipeline.',
      see: ['dialog-table', 'run']
    },
    'use-output': {
      group: 'Use mode', title: 'Output', kind: 'Selector',
      text: 'Chooses which result of the component to show under Result.',
      see: ['use-result']
    },
    'use-result': {
      group: 'Use mode', title: 'Result', kind: 'Display',
      text: 'The value of the chosen output, or the reason why there is none. You can select the text and copy it.',
      see: ['use-output', 'use-progress']
    },
    'use-progress': {
      group: 'Use mode', title: 'Run progress', kind: 'Display',
      text: 'Counts the finished steps. Run pipeline runs the whole graph, including the steps that feed the component.',
      see: ['run', 'status']
    }
  },

  // spots: areas of the screen to highlight.
  tour: [
    {
      screen: 'build', spots: ['node-source', 'node-scale'], title: 'Start with two steps',
      text: 'This is the graph you see when you first open the app. Number source gives the number 7. Scale number multiplies it by 3. The app starts with Viewer above Step inspector. Here they are swapped to show more settings.'
    },
    {
      screen: 'build', spots: ['wire-source-scale'], title: 'The wire carries the number',
      text: 'It goes from the output of the first step to the input of the second. The second step waits for it.'
    },
    {
      screen: 'build', spots: ['run'], title: 'Press Run pipeline',
      text: 'The app runs both steps in order. The text on its left says when the pipeline is complete.'
    },
    {
      screen: 'build', spots: ['viewer-value'], title: 'Read the result',
      text: 'Viewer shows 21, the output of the selected step. Click Number source in the graph and it shows 7.'
    },
    {
      screen: 'build', spots: ['gantt-timeline', 'gantt-run'], title: 'See where the time went',
      text: 'The second step has the long bar, because the app starts Python to run it.'
    },
    {
      screen: 'build', spots: ['param-factor'], title: 'Change a setting',
      text: 'Select Scale number, type 5 in Factor and press Enter. The old result disappears. Run again to get 35.'
    },
    {
      screen: 'build', spots: ['method'], title: 'Switch to C++',
      text: 'Choose Multiply · C++ and run again. The result and the wires stay the same, and the bar gets much shorter.'
    },
    {
      screen: 'build', spots: ['undo'], title: 'Take it back',
      text: 'Undo reverses your changes one at a time, so you can try things safely.'
    },
    {
      screen: 'image', spots: ['image-preview'], title: 'Try it on a picture',
      text: 'Open Graph → Workflows → Image contours and run it. Five steps find the three shapes and draw their outlines.'
    }
  ]
};
