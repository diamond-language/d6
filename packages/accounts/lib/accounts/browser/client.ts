/** A GraphQL document that knows its result and variables, as `graphql(...)` from GraphQL Code Generator returns. */
export type Operation<Result, Variables> = {
  toString(): string;
  __apiType?: (variables: Variables) => Result;
};

/** What went wrong with a request. Branch on `code`, which is the server's or one of these, never on the message. */
export class ApiError extends Error {
  constructor(
    /** `NETWORK` when no usable answer came back, and `INTERNAL` when the server broke. */
    readonly code: string,
    message: string,
    /** The answer's HTTP status, or 0 when there was none. */
    readonly status = 0,
  ) {
    super(message);
    this.name = "ApiError";
  }
}

type Hooks = {
  /** The session's token, or null when signed out. */
  token: () => string | null;
  /** The server refused a request that carried the session's token. */
  unauthenticated: () => void;
};
const signedOut: Hooks = { token: () => null, unauthenticated: () => {} };
let hooks = signedOut;

/** SessionProvider calls this. Without arguments, requests go out signed out again. */
export function configureClient(next: Hooks = signedOut) {
  hooks = next;
}

/** Where the API lives. Empty means this origin: Vite's proxy, or nginx in production. */
const base = (import.meta.env?.VITE_API_URL as string | undefined) ?? "";

type Problem = { message: string; code?: string; extensions?: { code?: string } };
type Answer = { errors?: Problem[]; error?: Problem };

async function send(
  path: string,
  init: Omit<RequestInit, "headers"> & { headers: Record<string, string> },
  explicitToken?: string,
) {
  const token = explicitToken || hooks.token();
  const headers = { ...init.headers };
  if (token) headers.Authorization = `Bearer ${token}`;
  let response: Response;
  try {
    response = await fetch(base + path, { ...init, headers });
  } catch (error) {
    // The page gave up on the request, which is nobody's fault.
    if (init.signal?.aborted) throw error;
    throw new ApiError(
      "NETWORK",
      "Could not reach the server. Check your connection and try again.",
    );
  }
  // nginx answers a body over its limit with a page of its own.
  if (response.status === 413) throw new ApiError("BAD_USER_INPUT", "That file is too large.", 413);
  const answer = (await response.json().catch(() => null)) as Answer | null;
  if (init.signal?.aborted) throw init.signal.reason;
  if (!answer)
    throw new ApiError(
      "NETWORK",
      "The server gave an answer this page can’t read. Try again in a moment.",
      response.status,
    );
  const problem = answer.errors?.[0] ?? answer.error;
  if (problem || !response.ok) {
    const code = problem?.extensions?.code ?? problem?.code ?? "INTERNAL";
    if (code === "UNAUTHENTICATED" && token && token === hooks.token()) hooks.unauthenticated();
    throw new ApiError(code, problem?.message ?? "The request failed.", response.status);
  }
  return { answer, status: response.status };
}

/**
 * Runs a GraphQL operation as whoever is signed in, and resolves to its data. `token` is for a request
 * as someone else.
 */
export async function request<Result, Variables>(
  operation: Operation<Result, Variables>,
  ...[variables, token, signal]: [Variables] extends [Record<string, never>]
    ? [variables?: Variables, token?: string, signal?: AbortSignal]
    : [variables: Variables, token?: string, signal?: AbortSignal]
): Promise<Result> {
  const { answer, status } = await send(
    "/graphql",
    {
      method: "POST",
      headers: { "Content-Type": "application/json" },
      body: JSON.stringify({ query: operation.toString(), variables }),
      signal,
    },
    token,
  );
  const { data } = answer as { data?: Result | null };
  if (data == null) throw new ApiError("INTERNAL", "The server returned no data.", status);
  return data;
}

/** Sends a file's bytes to a route that answers with JSON, and resolves to that answer. */
export async function upload<Result>(
  path: string,
  body: Blob,
  {
    method = "POST",
    headers = {},
    signal,
  }: { method?: string; headers?: Record<string, string>; signal?: AbortSignal } = {},
): Promise<Result> {
  const { answer } = await send(path, {
    method,
    headers: { "Content-Type": "application/octet-stream", ...headers },
    body,
    signal,
  });
  return answer as Result;
}

/** A message fit for a person, whatever was thrown. */
export function errorMessage(error: unknown): string {
  if (error instanceof ApiError && error.code === "INTERNAL")
    return "Something went wrong on the server. Try again in a moment.";
  return error instanceof Error ? error.message : "Something went wrong. Try again.";
}
