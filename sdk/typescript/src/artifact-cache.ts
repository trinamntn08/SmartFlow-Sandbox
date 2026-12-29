export interface ArtifactCacheLimits {
  readonly byteLimit: number;
  readonly entryLimit: number;
}

export const defaultCacheLimits: ArtifactCacheLimits = { byteLimit: 12 * 1024 * 1024, entryLimit: 48 };

/** Two bytes per UTF-16 code unit of the JSON text. A value that JSON cannot represent has no estimate. */
export function estimateJsonBytes(value: unknown): number | undefined {
  try {
    const text = JSON.stringify(value);
    return text === undefined ? undefined : text.length * 2;
  } catch {
    return undefined;
  }
}

/** Least-recently-used store bounded by entry count and estimated size. */
export function createArtifactCache<Value>({ byteLimit, entryLimit }: ArtifactCacheLimits = defaultCacheLimits) {
  const entries = new Map<string, { readonly value: Value; readonly size: number }>();
  let bytes = 0;

  function drop(key: string) {
    const entry = entries.get(key);
    if (!entry) return;
    bytes -= entry.size;
    entries.delete(key);
  }

  return {
    get bytes() { return bytes; },
    get size() { return entries.size; },
    /** Returns false when the value is too large to keep. An existing entry under the key then stays. */
    remember(key: string, value: Value, size: number): boolean {
      if (!(size >= 0) || size > byteLimit) return false;
      drop(key);
      entries.set(key, { value, size });
      bytes += size;
      while (entries.size && (bytes > byteLimit || entries.size > entryLimit)) drop(entries.keys().next().value!);
      return entries.has(key);
    },
    recall(key: string): Value | undefined {
      const entry = entries.get(key);
      if (!entry) return undefined;
      entries.delete(key);
      entries.set(key, entry);
      return entry.value;
    },
    clear() {
      entries.clear();
      bytes = 0;
    },
  };
}
