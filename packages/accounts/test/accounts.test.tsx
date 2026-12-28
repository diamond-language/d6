import { act, screen, waitFor } from "@testing-library/react";
import userEvent from "@testing-library/user-event";
import { ApiError } from "./app/accounts/client";
import { returnPath } from "./app/accounts/session";
import { ada, inAnHour, open, server, storageKey, stored } from "./world";

const ended = () => new ApiError("UNAUTHENTICATED", "sign in first");
const heading = (name: string | RegExp) => screen.findByRole("heading", { name });
const press = (name: string) => userEvent.click(screen.getByRole("button", { name }));
const type = (label: string, text: string) => userEvent.type(screen.getByLabelText(label), text);
const address = () => screen.getByRole("status", { name: "" }).textContent;

describe("signing in", () => {
  it("goes back to the page that asked, as the new account", async () => {
    const { named } = server({
      SignIn: () => ({ signIn: { token: "new", expiresAt: String(inAnHour()), account: ada } }),
      Notes: () => ({ notes: "" }),
    });
    open("/trips/7?day=2");
    await heading("Welcome back");
    await type("Email", "ada@example.com");
    await type("Password", "correct horse");
    await press("Sign in");
    await heading("Notes of ada@example.com at /trips/7?day=2");
    await waitFor(() => expect(named("Notes")[0]?.token).toBe("new"));
    expect(JSON.parse(localStorage.getItem(storageKey) ?? "")).toMatchObject({ token: "new" });
  });

  it("shows why it failed, and stays", async () => {
    server({ SignIn: () => new ApiError("UNAUTHENTICATED", "invalid email or password") });
    open("/sign-in");
    await type("Email", "ada@example.com");
    await type("Password", "wrong");
    await press("Sign in");
    expect(await screen.findByText("invalid email or password")).toBeInTheDocument();
    expect(localStorage.getItem(storageKey)).toBeNull();
  });

  it("keeps the way back when someone needs an account first", async () => {
    server({
      SignUp: () => ({ signUp: { token: "new", expiresAt: inAnHour(), account: ada } }),
      Notes: () => ({ notes: "" }),
    });
    open("/trips/7");
    await userEvent.click(await screen.findByRole("link", { name: "Create an account" }));
    await type("Your name", "Ada");
    await type("Email", "ada@example.com");
    await type("Password", "correct horse");
    await press("Create account");
    await heading(/at \/trips\/7$/);
  });

  it("skips the form for someone who is signed in", async () => {
    stored();
    server({ Me: () => ({ me: ada }), Notes: () => ({ notes: "" }) });
    open("/sign-in?next=%2Ftrips");
    await heading(/at \/trips$/);
  });

  it("only ever returns to this site", () => {
    const next = (path: string) => returnPath(`?next=${encodeURIComponent(path)}`, "/home");
    expect(next("/a/b?c=1#d")).toBe("/a/b?c=1#d");
    const elsewhere = [
      "https://evil.example",
      "//evil.example",
      "/\\evil.example",
      "/\t/evil.example",
    ];
    for (const path of [...elsewhere, "javascript:alert(1)", ""]) expect(next(path)).toBe("/home");
  });
});

describe("a stored session", () => {
  it("is used, whichever way its end was written, until then", async () => {
    stored("old", String(inAnHour()));
    server({ Me: () => ({ me: ada }), Notes: () => ({ notes: "" }) });
    const { unmount } = open();
    await heading(/^Notes of/);
    unmount();
    stored("old", 1000);
    open();
    await heading("Welcome back");
  });

  it("ends when the server says so, and comes back to the same page", async () => {
    stored();
    let alive = true;
    server({
      Me: () => (alive ? { me: ada } : ended()),
      Notes: () => (alive ? { notes: "" } : ended()),
      SignIn: () => {
        alive = true;
        return { signIn: { token: "new", expiresAt: inAnHour(), account: ada } };
      },
    });
    open("/trips/7");
    await heading(/^Notes of/);
    alive = false;
    await press("Again");
    await screen.findByText("Your session ended. Sign in again to carry on.");
    expect(localStorage.getItem(storageKey)).toBeNull();
    await type("Email", "ada@example.com");
    await type("Password", "correct horse");
    await press("Sign in");
    await heading(/at \/trips\/7$/);
  });

  it("outlives a refusal that isn't about the session, such as a wrong current password", async () => {
    stored();
    const wrong = () => new ApiError("UNAUTHENTICATED", "current password is incorrect");
    const { named } = server({ Me: () => ({ me: ada }), Notes: wrong });
    open();
    expect(await screen.findByText("current password is incorrect")).toBeInTheDocument();
    await waitFor(() => expect(named("Me").length).toBeGreaterThan(1));
    expect(await heading(/^Notes of/)).toBeInTheDocument();
    expect(localStorage.getItem(storageKey)).not.toBeNull();
  });

  it("outlives a server that is away", async () => {
    stored();
    vi.stubGlobal("fetch", async () => {
      throw new TypeError("Failed to fetch");
    });
    open();
    expect(await screen.findByText(/Could not reach the server/)).toBeInTheDocument();
    expect(localStorage.getItem(storageKey)).not.toBeNull();
  });

  it("is over once the person signs out, even if the server can't be told", async () => {
    stored();
    server({
      Me: () => ({ me: ada }),
      Notes: () => ({ notes: "" }),
      SignOut: () => new ApiError("INTERNAL", "down"),
    });
    open("/trips/7");
    await heading(/^Notes of/);
    await press("Sign out");
    await heading("Welcome back");
    expect(address()).toBe("/sign-in");
    expect(localStorage.getItem(storageKey)).toBeNull();
  });

  it("follows the other tabs", async () => {
    stored();
    server({ Me: () => ({ me: ada }), Notes: () => ({ notes: "" }) });
    open();
    await heading(/^Notes of/);
    localStorage.removeItem(storageKey);
    act(() => void window.dispatchEvent(new StorageEvent("storage", { key: storageKey })));
    await heading("Welcome back");
    stored("other");
    act(() => void window.dispatchEvent(new StorageEvent("storage", { key: storageKey })));
    await heading(/^Notes of/);
  });
});

describe("a forgotten password", () => {
  it("never says whether an address has an account", async () => {
    server({ AskReset: () => ({ ask: true }) });
    open("/forgot-password");
    await type("Email", "who@example.com");
    await press("Send the link");
    expect(await screen.findByText(/If an account uses who@example.com/)).toBeInTheDocument();
  });

  it("is replaced with the link's token, and ends the session here", async () => {
    stored();
    const { named } = server({ Me: () => ({ me: ada }), Reset: () => ({ reset: true }) });
    open("/reset-password?token=abc");
    expect(screen.queryByLabelText("Reset token")).not.toBeInTheDocument();
    await type("New password", "battery staple");
    await press("Change password");
    expect(await screen.findByText(/signed out everywhere/)).toBeInTheDocument();
    expect(named("Reset")[0]?.variables).toEqual({ token: "abc", password: "battery staple" });
    expect(localStorage.getItem(storageKey)).toBeNull();
  });

  it("asks for the token when the link has none", () => {
    server({});
    open("/reset-password");
    expect(screen.getByLabelText("Reset token")).toBeInTheDocument();
  });
});

describe("verifying an email", () => {
  it("happens once from the link", async () => {
    const { named } = server({ Verify: () => ({ verify: true }) });
    open("/verify-email?token=abc");
    expect(await screen.findByText("Your email address is verified.")).toBeInTheDocument();
    expect(named("Verify")).toHaveLength(1);
  });

  it("explains a link without its token", async () => {
    server({});
    open("/verify-email");
    expect(await screen.findByText(/missing its token/)).toBeInTheDocument();
  });

  it("can stand in front of the app, which opens once it's done", async () => {
    stored();
    let emailVerified = false;
    server({
      Me: () => ({ me: { ...ada, emailVerified } }),
      Notes: () => ({ notes: "" }),
      Resend: () => ({ resend: true }),
    });
    open();
    await heading("Verify your email");
    await press("Send the link again");
    expect(await screen.findByText("A new link is on its way.")).toBeInTheDocument();
    emailVerified = true;
    await press("I’ve verified it");
    await heading(/^Notes of/);
  });
});
