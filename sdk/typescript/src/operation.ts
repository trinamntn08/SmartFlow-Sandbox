import type { ExecutionContext, FlowNode, Schema } from './contracts.js';
import type { AlgorithmContract, NodeContract, NodeDefinition } from './registry.js';

type Operation = Omit<FlowNode, 'id'>;

// Listener registration can span invocations. Bind each method once per host without retaining either.
const boundMethods = new WeakMap<object, WeakMap<Function, Function>>();

function hostMember(host: object, key: string | symbol) {
  const member = Reflect.get(host, key);
  if (typeof member !== 'function' || key === 'constructor' || Object.hasOwn(host, key)) return member;
  let methods = boundMethods.get(host);
  if (!methods) {
    methods = new WeakMap();
    boundMethods.set(host, methods);
  }
  if (!methods.has(member)) methods.set(member, member.bind(host));
  return methods.get(member);
}

export interface OperationRequest extends Operation {
  readonly inputs: Readonly<Record<string, unknown>>;
}

/** Bind a versioned operation and normalize its settings before dispatch. */
export function resolveOperation<Ports, A extends AlgorithmContract>(
  registry: ReadonlyMap<string, NodeContract<Ports, A>>, request: Operation, unsupported = 'Unsupported',
) {
  const { contract, algorithm: method } = request;
  const definition = registry.get(contract.id);
  if (!definition || definition.version !== contract.version) {
    throw new Error(`${unsupported} contract ${contract.id}@${contract.version}.`);
  }
  const algorithm = definition.algorithms.get(method.id);
  if (!algorithm || algorithm.version !== method.version) {
    throw new Error(`${unsupported} algorithm ${method.id}@${method.version}.`);
  }
  return { definition, algorithm, params: algorithm.settings(request.params) };
}

/** Invoke one step for a scheduler that supplies settled, schema-checked values. Hosts can check payload identity. */
export async function invokeOperation<Ports, Context>(
  registry: ReadonlyMap<string, NodeDefinition<Ports, Context>>, request: OperationRequest,
  context: Context & Pick<ExecutionContext, 'signal' | 'onProgress'>,
  checkInput?: (schema: Schema<Ports>, value: unknown, port: string) => void | Promise<void>,
) {
  const { signal } = context;
  signal.throwIfAborted();
  const { definition, algorithm, params } = resolveOperation(registry, request);
  const values: Record<string, Ports[Schema<Ports>]> = Object.create(null);
  for (const [port, spec] of Object.entries(definition.inputs)) {
    const input = Object.hasOwn(request.inputs, port) ? request.inputs[port] : undefined;
    if (input == null) {
      if (!spec.optional) throw new Error(`Missing required input ${port}.`);
      continue;
    }
    if (checkInput) {
      await checkInput(spec.schema, input, port);
      signal.throwIfAborted();
    }
    values[port] = input as Ports[Schema<Ports>];
  }
  signal.throwIfAborted();
  let running = true;
  const onProgress = (done: number, total: number | null) => {
    if (running && !signal.aborted) context.onProgress(done, total);
  };
  // Use a separate target even for frozen hosts. Getters and methods need the original receiver
  // for private fields, while each invocation owns its progress callback and signal.
  const view: typeof context = Object.create(context);
  function read(key: string | symbol) {
    if (key === 'signal') return signal;
    if (key === 'onProgress') return onProgress;
    return hostMember(context, key);
  }
  // Keep the host's enumerable fields available to operations that spread the call into another object.
  for (const key of new Set([...Reflect.ownKeys(context), 'signal', 'onProgress'])) {
    const enumerable = key === 'signal' || key === 'onProgress' || Object.prototype.propertyIsEnumerable.call(context, key);
    Object.defineProperty(view, key, { enumerable, get: () => read(key) });
  }
  const call = new Proxy(view, { get: (_, key) => read(key) });
  try {
    const outcome = await algorithm.run(values, params, call);
    signal.throwIfAborted();
    return outcome;
  } finally {
    running = false;
  }
}
