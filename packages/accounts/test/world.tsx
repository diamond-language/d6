import { QueryClient, QueryClientProvider, useQuery } from "@tanstack/react-query";
import { render } from "@testing-library/react";
import { StrictMode } from "react";
import { MemoryRouter, Route, Routes, useLocation } from "react-router";
import { vi } from "vitest";
import { ApiError, errorMessage, type Operation, request } from "./app/accounts/client";
import { createAccountPages, type FrameProps } from "./app/accounts/pages";
import { createSession, type SignedIn, ToSignIn } from "./app/accounts/session";

// A small app on the cut, against a pretend server.

export type Account = { email: string; emailVerified: boolean };
type NoVariables = Record<string, never>;
export function operation<Result, Variables = NoVariables>(name: string) {
  return { toString: () => `query ${name} { x }` } as Operation<Result, Variables>;
}

export const Me = operation<{ me: Account }>("Me");
const SignIn = operation<{ signIn: SignedIn<Account> }, { email: string; password: string }>(
  "SignIn",
);
const SignUp = operation<
  { signUp: SignedIn<Account> },
  { name: string; email: string; password: string }
>("SignUp");
const SignOut = operation<{ signOut: boolean }>("SignOut");
const AskReset = operation<{ ask: boolean }, { email: string }>("AskReset");
const Reset = operation<{ reset: boolean }, { token: string; password: string }>("Reset");
const Verify = operation<{ verify: boolean }, { token: string }>("Verify");
const Resend = operation<{ resend: boolean }>("Resend");
const Notes = operation<{ notes: string }>("Notes");

type Call = { name: string; variables: unknown; token: string | null };
type Handler = (variables: Record<string, string>) => unknown;

/** Answers each operation with its handler's data, or with the ApiError it returns. */
export function server(handlers: Record<string, Handler>) {
  const calls: Call[] = [];
  const answer = vi.fn(async (_url: string, init: RequestInit) => {
    const { query, variables } = JSON.parse(String(init.body));
    const name = query.split(" ")[1];
    const { Authorization } = init.headers as Record<string, string>;
    calls.push({ name, variables, token: Authorization?.replace("Bearer ", "") ?? null });
    const result = handlers[name]?.(variables ?? {}) ?? new ApiError("INTERNAL", `no ${name}`);
    if (result instanceof ApiError)
      return Response.json({
        errors: [{ message: result.message, extensions: { code: result.code } }],
      });
    return Response.json({ data: result });
  });
  vi.stubGlobal("fetch", answer);
  return { calls, named: (name: string) => calls.filter((call) => call.name === name) };
}

export const ada: Account = { email: "ada@example.com", emailVerified: true };
export const inAnHour = () => Math.floor(Date.now() / 1000) + 3600;
export const storageKey = "test.session";
export function stored(token = "old", expiresAt: number | string = inAnHour()) {
  localStorage.setItem(storageKey, JSON.stringify({ token, expiresAt }));
}

const { SessionProvider, useSession } = createSession<Account>({
  storageKey,
  loadAccount: async (signal) => (await request(Me, {}, undefined, signal)).me,
  signOut: () => request(SignOut),
});

function Frame({ title, description, children, links }: FrameProps) {
  return (
    <main>
      <h1>{title}</h1>
      <p>{description}</p>
      {children}
      <nav>{links}</nav>
    </main>
  );
}

const pages = createAccountPages<Account>({
  app: "Notes",
  Frame,
  useSession,
  nameField: { label: "Your name", maxLength: 80 },
  words: {
    signIn: { title: "Welcome back", description: "Sign in to see your notes." },
    signUp: { title: "Create your account" },
  },
  signIn: async (email, password) => (await request(SignIn, { email, password })).signIn,
  signUp: async (name, email, password) =>
    (await request(SignUp, { name, email, password })).signUp,
  requestReset: (email) => request(AskReset, { email }),
  resetPassword: (token, password) => request(Reset, { token, password }),
  verifyEmail: (token) => request(Verify, { token }),
  requestVerification: () => request(Resend),
});

function Home() {
  const session = useSession();
  const { pathname, search } = useLocation();
  const notes = useQuery({
    queryKey: ["notes"],
    queryFn: () => request(Notes),
    enabled: session.signedIn,
  });
  if (!session.signedIn) return <ToSignIn left={session.left} />;
  if (session.error) return <p>{errorMessage(session.error)}</p>;
  if (!session.account) return <p>Loading</p>;
  if (!session.account.emailVerified)
    return <pages.VerificationRequired account={session.account} />;
  return (
    <main>
      <h1>
        Notes of {session.account.email} at {pathname + search}
      </h1>
      {notes.isError && <p>{errorMessage(notes.error)}</p>}
      <button type="button" onClick={() => void session.signOut()}>
        Sign out
      </button>
      <button type="button" onClick={() => void notes.refetch()}>
        Again
      </button>
    </main>
  );
}

function Address() {
  const { pathname, search } = useLocation();
  return <output>{pathname + search}</output>;
}

export function open(route = "/") {
  const client = new QueryClient({ defaultOptions: { queries: { retry: false } } });
  return render(
    <StrictMode>
      <QueryClientProvider client={client}>
        <MemoryRouter initialEntries={[route]}>
          <SessionProvider>
            <Address />
            <Routes>
              <Route path="/sign-in" element={<pages.SignIn />} />
              <Route path="/sign-up" element={<pages.SignUp />} />
              <Route path="/forgot-password" element={<pages.ForgotPassword />} />
              <Route path="/reset-password" element={<pages.ResetPassword />} />
              <Route path="/verify-email" element={<pages.VerifyEmail />} />
              <Route path="*" element={<Home />} />
            </Routes>
          </SessionProvider>
        </MemoryRouter>
      </QueryClientProvider>
    </StrictMode>,
  );
}
