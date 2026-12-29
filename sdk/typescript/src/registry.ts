import type { ExecutionContext, FlowOutcome, FlowParameters, Schema } from './contracts.js';

export interface PortSpec<S extends string> {
  readonly schema: S;
  readonly optional?: true;
}

export type PortSpecs<Ports> = Readonly<Record<string, PortSpec<Schema<Ports>>>>;
type Inputs<Ports> = Readonly<Record<string, Ports[Schema<Ports>] | undefined>>;
type PortValues<Ports, P extends PortSpecs<Ports>> = {
  readonly [K in keyof P]: Ports[P[K]['schema']] | (P[K]['optional'] extends true ? undefined : never);
};

/** Reads a node's parameters, filling defaults and rejecting what the algorithm does not accept. */
export type SettingsReader = ((input: FlowParameters) => FlowParameters) & {
  /** The rules behind the reader, when it was built from a table. An editor can show labels and limits from them. */
  readonly parameters?: Readonly<Record<string, NumberSetting>>;
};

/** What a graph is validated against: an algorithm's version and its parameter rules, without its code. */
export interface AlgorithmContract {
  readonly version: number;
  readonly settings: SettingsReader;
  /** The algorithm's name in an editor. */
  readonly title?: string;
}

type Run<In, Out, Context> =
  (input: In, params: FlowParameters, context: Context & ExecutionContext<Out, In>) => Promise<FlowOutcome<Out>> | FlowOutcome<Out>;

interface StreamingOptions<In, Out, Context> {
  readonly streamInput?: Extract<keyof In, string>;
  /** Incremental CPU-only work can run while decoder slots are occupied. */
  readonly lightweight?: boolean;
  /** A pure synchronous inspection view. Return undefined until there is enough evidence. */
  readonly preview?: (input: In, params: FlowParameters, context: Context) => Out | undefined;
}

export interface Algorithm<In, Out, Context> extends AlgorithmContract, StreamingOptions<In, Out, Context> {
  readonly run: Run<In, Out, Context>;
}

/** An algorithm as the runner sees it, after its typed ports have been erased. */
export type RegisteredAlgorithm<Ports, Context> = Algorithm<Inputs<Ports>, Ports[Schema<Ports>], Context>;

/** A node's ID, version, ports and algorithms. Enough to list it in an editor and to validate a graph. */
export interface NodeContract<Ports, A extends AlgorithmContract = AlgorithmContract> {
  readonly id: string;
  readonly version: number;
  /** The node's name in an editor. */
  readonly title?: string;
  readonly inputs: PortSpecs<Ports>;
  readonly output: { readonly port: string; readonly schema: Schema<Ports> };
  readonly algorithms: ReadonlyMap<string, A>;
}

/** A node contract whose algorithms can run. */
export type NodeDefinition<Ports, Context> = NodeContract<Ports, RegisteredAlgorithm<Ports, Context>>;

/** A contract declared on its own. `implement` adds the code for each declared algorithm. */
export interface StageContract<
  Ports, Context, P extends PortSpecs<Ports>, S extends Schema<Ports>, A extends Readonly<Record<string, AlgorithmContract>>,
> extends NodeContract<Ports> {
  implement(runs: { readonly [K in keyof A]: Run<PortValues<Ports, P>, Ports[S], Context> },
    options?: StreamingOptions<PortValues<Ports, P>, Ports[S], Context>): NodeDefinition<Ports, Context>;
}

/** Bind schema names to their payloads once, then infer each node's inputs and output from its ports. */
export function createNodeFactory<Ports, Context = object>() {
  function defineNode<const P extends PortSpecs<Ports>, const S extends Schema<Ports>>(definition: {
    readonly id: string;
    readonly version: number;
    readonly title?: string;
    readonly inputs: P;
    readonly output: { readonly port: string; readonly schema: S };
    readonly algorithms: Readonly<Record<string, Algorithm<PortValues<Ports, P>, Ports[S], Context>>>;
  }): NodeDefinition<Ports, Context> {
    const algorithms = new Map<string, RegisteredAlgorithm<Ports, Context>>();
    for (const [id, algorithm] of Object.entries(definition.algorithms)) {
      const { preview } = algorithm;
      algorithms.set(id, {
        ...algorithm,
        preview: preview && ((input, params, context) => preview(input as PortValues<Ports, P>, params, context)),
        // Compilation checks port schemas and execution resolves each required input.
        run: (input, params, context) => algorithm.run(input as PortValues<Ports, P>, params,
          context as Context & ExecutionContext<Ports[S], PortValues<Ports, P>>),
      });
    }
    return { ...definition, algorithms };
  }

  /** Declare a node without its code, for example to list and validate it before its implementation is available. */
  function contract<
    const P extends PortSpecs<Ports>, const S extends Schema<Ports>, const A extends Readonly<Record<string, AlgorithmContract>>,
  >(declaration: {
    readonly id: string;
    readonly version: number;
    readonly title?: string;
    readonly inputs: P;
    readonly output: { readonly port: string; readonly schema: S };
    readonly algorithms: A;
  }): StageContract<Ports, Context, P, S, A> {
    const { algorithms: declared, ...shape } = declaration;
    const algorithms = new Map<string, AlgorithmContract>(Object.entries(declared));
    return {
      ...shape, algorithms,
      implement(runs, options) {
        const implemented = new Map<string, RegisteredAlgorithm<Ports, Context>>();
        for (const [id, algorithm] of algorithms) {
          const run = runs[id as keyof A];
          const preview = options?.preview;
          implemented.set(id, {
            ...algorithm,
            ...options,
            preview: preview && ((input, params, context) => preview(input as PortValues<Ports, P>, params, context)),
            run: (input, params, context) => run(input as PortValues<Ports, P>, params,
              context as Context & ExecutionContext<Ports[S], PortValues<Ports, P>>),
          });
        }
        return { ...shape, algorithms: implemented };
      },
    };
  }

  return Object.assign(defineNode, { contract });
}

export interface NumberSetting {
  readonly defaultValue: number;
  readonly min: number;
  readonly max: number;
  readonly integer?: boolean;
  /** The parameter's name in an editor, with its unit. */
  readonly label?: string;
}

export function numberSettings(settings: Readonly<Record<string, NumberSetting>> = {}): SettingsReader {
  const read = (input: FlowParameters): FlowParameters => {
    for (const name of Object.keys(input)) {
      if (!Object.hasOwn(settings, name)) throw new Error(`Unknown parameter ${name}.`);
    }
    return Object.fromEntries(Object.entries(settings).map(([name, rule]) => {
      const value = Object.hasOwn(input, name) ? input[name] : rule.defaultValue;
      if (typeof value !== 'number' || !Number.isFinite(value) || value < rule.min || value > rule.max
        || (rule.integer && !Number.isInteger(value))) {
        throw new Error(`${name} must be ${rule.integer ? 'an integer' : 'a number'} from ${rule.min} to ${rule.max}.`);
      }
      return [name, value];
    }));
  };
  return Object.assign(read, { parameters: settings });
}

/** For an algorithm that takes no parameters. */
export const noSettings = numberSettings();
