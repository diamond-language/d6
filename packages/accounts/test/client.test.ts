import { ApiError, configureClient, errorMessage, request, upload } from "./app/accounts/client";
import { Me, server } from "./world";

afterEach(() => configureClient());
const failure = (promise: Promise<unknown>) => promise.catch((error: unknown) => error);
const answerWith = (response: Response) => vi.stubGlobal("fetch", async () => response);

describe("request", () => {
  it("sends the session's token, unless it is given another", async () => {
    const { calls } = server({ Me: () => ({ me: {} }) });
    await request(Me);
    configureClient({ token: () => "mine", unauthenticated: () => {} });
    await request(Me);
    await request(Me, {}, "theirs");
    expect(calls.map(({ token }) => token)).toEqual([null, "mine", "theirs"]);
  });

  it("throws the server's code and message", async () => {
    server({ Me: () => new ApiError("FORBIDDEN", "not yours") });
    expect(await failure(request(Me))).toMatchObject({ code: "FORBIDDEN", message: "not yours" });
  });

  it("reports a refusal of the session's own token, and of no other", async () => {
    const unauthenticated = vi.fn();
    server({ Me: () => new ApiError("UNAUTHENTICATED", "sign in first") });
    configureClient({ token: () => null, unauthenticated });
    await failure(request(Me));
    configureClient({ token: () => "mine", unauthenticated });
    await failure(request(Me, {}, "theirs"));
    expect(unauthenticated).not.toHaveBeenCalled();
    await failure(request(Me));
    expect(unauthenticated).toHaveBeenCalledOnce();
  });

  it("says when the server can't be reached or answers with something else", async () => {
    vi.stubGlobal("fetch", async () => {
      throw new TypeError("Failed to fetch");
    });
    expect(await failure(request(Me))).toMatchObject({ code: "NETWORK", status: 0 });
    answerWith(new Response("<h1>Bad gateway</h1>", { status: 502 }));
    expect(await failure(request(Me))).toMatchObject({ code: "NETWORK", status: 502 });
  });

  it("leaves a request the page gave up on alone", async () => {
    const giveUp = new AbortController();
    giveUp.abort();
    vi.stubGlobal("fetch", async () => {
      throw giveUp.signal.reason;
    });
    expect(await failure(request(Me, {}, undefined, giveUp.signal))).toBe(giveUp.signal.reason);
  });
});

describe("upload", () => {
  it("sends the bytes and resolves to the answer", async () => {
    const fetched = vi.fn(async (_path: string, _init: RequestInit) => Response.json({ id: "7" }));
    vi.stubGlobal("fetch", fetched);
    configureClient({ token: () => "mine", unauthenticated: () => {} });
    const file = new Blob(["bytes"]);
    const answer = await upload<{ id: string }>("/files", file, { headers: { "X-Name": "a" } });
    expect(answer.id).toBe("7");
    expect(fetched).toHaveBeenCalledWith(
      "/files",
      expect.objectContaining({
        method: "POST",
        body: file,
        headers: {
          "Content-Type": "application/octet-stream",
          "X-Name": "a",
          Authorization: "Bearer mine",
        },
      }),
    );
  });

  it("explains a refusal, whichever of the two shapes it comes in, and a file nginx stops", async () => {
    const file = new Blob(["bytes"]);
    const problem = { code: "CONFLICT", message: "you have ten already" };
    answerWith(Response.json({ error: problem }, { status: 409 }));
    expect(await failure(upload("/files", file))).toMatchObject({ ...problem, status: 409 });
    const { code, message } = problem;
    answerWith(Response.json({ errors: [{ message, extensions: { code } }] }, { status: 409 }));
    expect(await failure(upload("/files", file))).toMatchObject({ ...problem, status: 409 });
    answerWith(new Response("<h1>Too large</h1>", { status: 413 }));
    expect(await failure(upload("/files", file))).toMatchObject({
      message: "That file is too large.",
    });
  });
});

it("errorMessage keeps the server's inner workings out of the page", () => {
  expect(errorMessage(new ApiError("INTERNAL", "nil has no method"))).not.toContain("nil");
  expect(errorMessage(new ApiError("CONFLICT", "that name is taken"))).toBe("that name is taken");
  expect(errorMessage("odd")).toBe("Something went wrong. Try again.");
});
