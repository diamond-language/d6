// biome-ignore-all lint/correctness/noComponentHookFactories: an app calls this once, at module level.

import { useQuery, useQueryClient } from "@tanstack/react-query";
import {
  createContext,
  type ReactNode,
  useCallback,
  useContext,
  useEffect,
  useLayoutEffect,
  useMemo,
  useRef,
  useState,
} from "react";
import { Navigate, useLocation } from "react-router";
import { ApiError, configureClient } from "./client";

/** What signing in returns. */
export type SignedIn<Account> = { token: string; expiresAt: number | string; account: Account };

export type Session<Account> = {
  /** The session's token, or "" when signed out. */
  token: string;
  signedIn: boolean;
  /** The signed-in account, once the server has sent it. */
  account: Account | null;
  /** The account is on its way. */
  loading: boolean;
  /** Why the account couldn't be loaded, when it couldn't. */
  error: Error | null;
  /** The server ended the session, as opposed to the person signing out. */
  expired: boolean;
  /** The person signed out here, and nobody has signed in since. */
  left: boolean;
  signIn: (result: SignedIn<Account>) => void;
  /** Signs out, here and on the server. It works offline too. */
  signOut: () => Promise<void>;
  /** Forgets the session here, when the server has already ended it. */
  forget: () => void;
  /** Puts a changed account in place without asking the server. */
  setAccount: (account: Account) => void;
  /** Asks the server for the account again. */
  refresh: () => Promise<Account | null>;
};

export type SessionConfig<Account> = {
  /** The localStorage key that holds the session. */
  storageKey: string;
  /** Asks the server for the signed-in account. */
  loadAccount: (signal?: AbortSignal) => Promise<Account>;
  /** Ends the session on the server. */
  signOut: () => Promise<unknown>;
  /**
   * How often to ask for the account again, in milliseconds, or false. An app that is closed until the
   * email is verified asks every few seconds, to notice when the link is opened in another tab.
   */
  pollEvery?: (account: Account) => number | false;
};

type Stored = { token: string; expiresAt: number };

function load(key: string): Stored | null {
  try {
    const { token, expiresAt } = JSON.parse(localStorage.getItem(key) ?? "null") ?? {};
    const usable = typeof token === "string" && Number(expiresAt) * 1000 > Date.now();
    return usable ? { token, expiresAt: Number(expiresAt) } : null;
  } catch {
    return null;
  }
}

function save(key: string, stored: Stored | null) {
  try {
    if (stored) localStorage.setItem(key, JSON.stringify(stored));
    else localStorage.removeItem(key);
  } catch {
    // Storage is off: the session lasts until the tab closes.
  }
}

/** The query that holds the signed-in account. */
export const accountKey = ["account"];

/** An app's `SessionProvider`, which goes inside its QueryClientProvider and router, and `useSession`. */
export function createSession<Account>(config: SessionConfig<Account>) {
  const { storageKey } = config;
  const SessionContext = createContext<Session<Account> | null>(null);

  function SessionProvider({ children }: { children: ReactNode }) {
    const client = useQueryClient();
    const [stored, setStored] = useState(() => load(storageKey));
    const [ended, setEnded] = useState<"expired" | "left" | null>(null);
    const current = useRef(stored);
    const checking = useRef(false);

    // The client reads the token from `current`, so a request made before the next render has the new one.
    const change = useCallback((next: Stored | null) => {
      current.current = next;
      setStored(next);
    }, []);
    const clear = useCallback(
      (why: "expired" | "left" | null) => {
        save(storageKey, null);
        change(null);
        setEnded(why);
        client.clear();
      },
      [change, client],
    );

    // The server refuses a wrong current password as it does an ended session, so ask it which this was.
    const check = useCallback(async () => {
      if (checking.current) return;
      checking.current = true;
      const asked = current.current;
      try {
        await config.loadAccount();
      } catch (error) {
        const refused = error instanceof ApiError && error.code === "UNAUTHENTICATED";
        if (refused && current.current === asked) clear("expired");
      } finally {
        checking.current = false;
      }
    }, [clear]);

    // A layout effect, because the pages' queries start in effects that run before this component's.
    useLayoutEffect(() => {
      configureClient({
        token: () => current.current?.token ?? null,
        unauthenticated: () => void check(),
      });
      return () => configureClient();
    }, [check]);

    // Signing in or out in another tab applies here too.
    useEffect(() => {
      function sync(event: StorageEvent) {
        if (event.key !== storageKey && event.key !== null) return;
        const next = load(storageKey);
        if (next?.token === current.current?.token) return;
        change(next);
        setEnded(next ? null : "left");
        client.clear();
      }
      window.addEventListener("storage", sync);
      return () => window.removeEventListener("storage", sync);
    }, [change, client]);

    const query = useQuery({
      queryKey: accountKey,
      queryFn: ({ signal }) => config.loadAccount(signal),
      enabled: stored !== null,
      staleTime: 60_000,
      refetchInterval: ({ state }) =>
        (state.data !== undefined && config.pollEvery?.(state.data as Account)) || false,
    });
    const { data, error, isPending, refetch } = query;

    const signIn = useCallback(
      ({ token, expiresAt, account }: SignedIn<Account>) => {
        const next = { token, expiresAt: Number(expiresAt) };
        save(storageKey, next);
        client.setQueryData(accountKey, account);
        change(next);
        setEnded(null);
      },
      [change, client],
    );
    const signOut = useCallback(async () => {
      // The token may be dead already, or the server away; leaving is the point.
      await config.signOut().catch(() => {});
      clear("left");
    }, [clear]);
    const forget = useCallback(() => clear(null), [clear]);
    const setAccount = useCallback(
      (account: Account) => void client.setQueryData(accountKey, account),
      [client],
    );
    const refresh = useCallback(
      async () => (current.current ? ((await refetch()).data ?? null) : null),
      [refetch],
    );

    const session = useMemo<Session<Account>>(
      () => ({
        token: stored?.token ?? "",
        signedIn: stored !== null,
        account: stored ? (data ?? null) : null,
        loading: stored !== null && isPending,
        error: stored && data === undefined ? error : null,
        expired: ended === "expired",
        left: ended === "left",
        signIn,
        signOut,
        forget,
        setAccount,
        refresh,
      }),
      [stored, data, isPending, error, ended, signIn, signOut, forget, setAccount, refresh],
    );
    return <SessionContext value={session}>{children}</SessionContext>;
  }

  function useSession(): Session<Account> {
    const session = useContext(SessionContext);
    if (!session) throw new Error("useSession needs a <SessionProvider> around it");
    return session;
  }

  return { SessionProvider, useSession };
}

type Place = { pathname: string; search?: string; hash?: string };

/** `path` with the page to come back to in `?next=`. */
export function withReturn(path: string, { pathname, search = "", hash = "" }: Place) {
  const here = pathname + search + hash;
  return here === "/" ? path : `${path}?next=${encodeURIComponent(here)}`;
}

/** The page named in `?next=`, or `home`. Only paths on this site count, so a link can't send anyone elsewhere. */
export function returnPath(search: string, home = "/") {
  const next = new URLSearchParams(search).get("next");
  if (!next?.startsWith("/")) return home;
  try {
    const { origin, pathname, search, hash } = new URL(next, window.location.origin);
    return origin === window.location.origin ? pathname + search + hash : home;
  } catch {
    return home;
  }
}

/** Sends a signed-out visitor to sign in and then back here, unless they have just signed out. */
export function ToSignIn({ left, path = "/sign-in" }: { left: boolean; path?: string }) {
  const location = useLocation();
  return <Navigate to={left ? path : withReturn(path, location)} replace />;
}
