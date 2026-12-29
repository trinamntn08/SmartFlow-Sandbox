import type { Workspace } from './workspace.js';
import { workspaceDefaults } from './workspace-defaults.js';

export const historyLimit = workspaceDefaults.historyLimit;
type Document = Workspace<{ readonly nodes: readonly { readonly id: string }[] }, string>;
type Layout<W extends Document> = Pick<W, 'graph' | 'positions'>;

export interface WorkspaceHistory<W extends Document> {
  readonly workspace: W;
  readonly past: readonly Layout<W>[];
  readonly future: readonly Layout<W>[];
}

export type WorkspaceChange<W extends Document> =
  | { readonly type: 'update'; readonly update: (workspace: W) => W }
  | { readonly type: 'edit'; readonly layout: Layout<W>; readonly selection?: string | null }
  | { readonly type: 'load'; readonly workspace: W; readonly keepPanels?: boolean }
  | { readonly type: 'undo' | 'redo' };

/** Single-document undo. Snapshots share immutable graph data and exclude transient view changes. */
export function workspaceHistory<W extends Document>() {
  function openHistory(workspace: W): WorkspaceHistory<W> {
    return { workspace, past: [], future: [] };
  }

  function remember(entries: readonly Layout<W>[], { graph, positions }: Layout<W>) {
    return [...entries, { graph, positions }].slice(-historyLimit);
  }

  function withLayout(workspace: W, { graph, positions }: Layout<W>, selected = workspace.selection): W {
    const selection = graph.nodes.some(({ id }) => id === selected) ? selected : graph.nodes[0]?.id ?? null;
    return { ...workspace, graph, positions, selection };
  }

  function changeWorkspace(history: WorkspaceHistory<W>, change: WorkspaceChange<W>): WorkspaceHistory<W> {
    const { workspace, past, future } = history;
    switch (change.type) {
      case 'update': {
        const next = change.update(workspace);
        return next === workspace ? history : { ...history, workspace: next };
      }
      case 'edit':
        return { workspace: withLayout(workspace, change.layout, change.selection), past: remember(past, workspace), future: [] };
      case 'load': {
        const { panels, column, row } = workspace;
        return {
          workspace: change.keepPanels ? { ...change.workspace, panels, column, row } : change.workspace,
          past: remember(past, workspace), future: [],
        };
      }
      case 'undo': {
        const snapshot = past.at(-1);
        return snapshot ? { workspace: withLayout(workspace, snapshot), past: past.slice(0, -1), future: remember(future, workspace) } : history;
      }
      case 'redo': {
        const snapshot = future.at(-1);
        return snapshot ? { workspace: withLayout(workspace, snapshot), past: remember(past, workspace), future: future.slice(0, -1) } : history;
      }
    }
  }

  return { openHistory, changeWorkspace };
}
