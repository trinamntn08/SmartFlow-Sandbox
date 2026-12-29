export type Json = null | boolean | number | string | readonly Json[] | { readonly [key: string]: Json };
export type FlowParameters = Readonly<Record<string, Json>>;
export type FlowProgress = (done: number, total: number | null) => void;

export interface VersionRef {
  readonly id: string;
  readonly version: number;
}

export interface FlowNode {
  readonly id: string;
  readonly contract: VersionRef;
  readonly algorithm: VersionRef;
  readonly params: FlowParameters;
}

export interface Endpoint {
  readonly node: string;
  readonly port: string;
}

/** Version 1 host runner contract for existing TypeScript clients, distinct from native schema 2 workflow files. */
export interface FlowGraph {
  readonly schemaVersion: 1;
  readonly id: string;
  readonly nodes: readonly FlowNode[];
  readonly edges: readonly { readonly from: Endpoint; readonly to: Endpoint }[];
}

export type Schema<Ports> = Extract<keyof Ports, string>;

/**
 * `reason` is text for a person. `code` is an optional stable identifier for callers that branch on the cause.
 */
export type FlowOutcome<T> =
  | { readonly status: 'ok'; readonly value: T }
  | {
    readonly status: 'insufficient-evidence' | 'unsupported-input' | 'execution-error';
    readonly reason: string;
    readonly code?: string;
  };

export interface FlowNodeArtifact<Ports> {
  readonly nodeId: string;
  readonly port: string;
  readonly key: string;
  readonly schema: Schema<Ports>;
  readonly outcome: FlowOutcome<Ports[Schema<Ports>]> | { readonly status: 'blocked'; readonly reason: string };
}

export interface FlowNodeReport {
  readonly id: string;
  readonly status: 'waiting' | 'running' | 'complete' | 'reused' | 'blocked' | 'unavailable' | 'failed' | 'cancelled';
  readonly reason?: string;
  readonly code?: string;
  readonly outcome?: FlowOutcome<unknown>['status'];
  readonly done?: number;
  readonly total?: number | null;
  readonly timingMs?: number;
  /** Relative to the run's monotonic clock. Reused and unstarted nodes have no invocation start. */
  readonly readyMs?: number;
  readonly startedMs?: number;
  readonly finishedMs?: number;
  readonly artifactKey?: string;
  readonly inputKeys?: Readonly<Record<string, string>>;
}

export interface RunSnapshot<Ports, Source> {
  readonly schemaVersion: 1;
  readonly id: string;
  readonly graph: FlowGraph;
  readonly resolvedGraph?: FlowGraph;
  readonly source: Source;
  readonly provenance: FlowParameters;
  readonly phase: 'running' | 'complete' | 'cancelled' | 'failed';
  readonly nodes: readonly FlowNodeReport[];
  readonly elapsedMs?: number;
  readonly artifacts?: readonly FlowNodeArtifact<Ports>[];
  readonly diagnostics?: readonly string[];
}

export interface ExecutionContext<Output = never, Inputs = object> {
  readonly signal: AbortSignal;
  readonly onProgress: FlowProgress;
  /** Publish an immutable cumulative output. Only a terminal success can enter the cache. */
  readonly publishPartial?: (value: Output) => void;
  /** For the designated streaming input, yields its latest prefix and eventually its complete value. */
  readonly inputUpdates?: <K extends keyof Inputs>(port: K) => AsyncIterable<Exclude<Inputs[K], undefined>>;
}
