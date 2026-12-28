// biome-ignore-all lint/correctness/noComponentHookFactories: an app calls this once, at module level.

import { useMutation } from "@tanstack/react-query";
import {
  type ComponentProps,
  type ComponentType,
  type FormEvent,
  type ReactNode,
  useEffect,
  useRef,
  useState,
} from "react";
import { Link, Navigate, useLocation, useNavigate, useSearchParams } from "react-router";
import { Button, Notice, Spinner, TextField } from "../ui/ui";
import { errorMessage } from "./client";
import { returnPath, type Session, type SignedIn } from "./session";

export type FrameProps = {
  title: string;
  description?: ReactNode;
  children?: ReactNode;
  /** The links to the other account pages. */
  links?: ReactNode;
};

type Words = { title: string; description?: ReactNode };

export type AccountPagesConfig<Account> = {
  /** The app's name, as people know it. */
  app: string;
  /** The app's own look around each page. */
  Frame: ComponentType<FrameProps>;
  useSession: () => Session<Account>;
  /** Where to go after signing in, when no page asked for it. */
  home?: string;
  paths?: { signIn: string; signUp: string; forgotPassword: string };
  /** The field for the name an account goes by: its label, and any limits. */
  nameField: Omit<ComponentProps<typeof TextField>, "value" | "onChange">;
  words: {
    signIn: Words;
    signUp: Words;
    /** Which address to type when asking for a reset link. */
    forgotPassword?: ReactNode;
    /** What the server does with an address; the default is "an account". */
    account?: string;
  };
  signIn: (email: string, password: string) => Promise<SignedIn<Account>>;
  signUp: (name: string, email: string, password: string) => Promise<SignedIn<Account>>;
  requestReset: (email: string) => Promise<unknown>;
  resetPassword: (token: string, password: string) => Promise<unknown>;
  verifyEmail: (token: string) => Promise<unknown>;
  /** Sends the signed-in account a new verification link. */
  requestVerification: (account: Account) => Promise<unknown>;
  /** Where to go once an email is verified. Without it, the page says so and stays. */
  afterVerifying?: (account: Account | null) => string;
};

const defaultPaths = {
  signIn: "/sign-in",
  signUp: "/sign-up",
  forgotPassword: "/forgot-password",
};
// The server's own limits. It counts bytes, so it has the last word on a long password.
const newPassword = { minLength: 8, maxLength: 72, autoComplete: "new-password" };

/** The pages for signing in and up, a forgotten password and verifying an email, in an app's own frame. */
export function createAccountPages<Account extends { email: string }>(
  config: AccountPagesConfig<Account>,
) {
  const { app, Frame, useSession, home = "/", paths = defaultPaths, words } = config;

  /** A form that sends once at a time and says what went wrong. */
  function Form({
    send,
    label,
    children,
  }: {
    send: { mutate: () => void; isPending: boolean; error: Error | null };
    label: string;
    children: ReactNode;
  }) {
    function submit(event: FormEvent) {
      event.preventDefault();
      if (!send.isPending) send.mutate();
    }
    return (
      <form className="accounts-form" onSubmit={submit}>
        {children}
        {send.error && <Notice tone="error">{errorMessage(send.error)}</Notice>}
        <Button type="submit" variant="primary" busy={send.isPending}>
          {label}
        </Button>
      </form>
    );
  }

  /** Signs in with what `enter` answers, then goes back to the page that asked for it. */
  function useEntry(enter: () => Promise<SignedIn<Account>>) {
    const session = useSession();
    const navigate = useNavigate();
    const { search } = useLocation();
    const destination = returnPath(search, home);
    const entry = useMutation({
      mutationFn: enter,
      onSuccess: (result) => {
        session.signIn(result);
        navigate(destination, { replace: true });
      },
    });
    const already = session.signedIn && entry.isIdle;
    return { entry, search, already: already && <Navigate to={destination} replace /> };
  }

  function SignIn() {
    const { expired } = useSession();
    const [email, setEmail] = useState("");
    const [password, setPassword] = useState("");
    const { entry, search, already } = useEntry(() => config.signIn(email, password));
    if (already) return already;
    return (
      <Frame
        title={words.signIn.title}
        description={
          expired ? "Your session ended. Sign in again to carry on." : words.signIn.description
        }
        links={
          <>
            <span>
              New to {app}? <Link to={paths.signUp + search}>Create an account</Link>
            </span>
            <Link to={paths.forgotPassword}>Forgot your password?</Link>
          </>
        }
      >
        <Form send={entry} label="Sign in">
          <TextField
            label="Email"
            type="email"
            autoComplete="username"
            autoFocus
            required
            value={email}
            onChange={(event) => setEmail(event.target.value)}
          />
          <TextField
            label="Password"
            type="password"
            autoComplete="current-password"
            required
            value={password}
            onChange={(event) => setPassword(event.target.value)}
          />
        </Form>
      </Frame>
    );
  }

  function SignUp() {
    const [name, setName] = useState("");
    const [email, setEmail] = useState("");
    const [password, setPassword] = useState("");
    const { entry, search, already } = useEntry(() => config.signUp(name, email, password));
    if (already) return already;
    return (
      <Frame
        {...words.signUp}
        links={
          <span>
            Already have an account? <Link to={paths.signIn + search}>Sign in</Link>
          </span>
        }
      >
        <Form send={entry} label="Create account">
          <TextField
            autoFocus
            required
            {...config.nameField}
            value={name}
            onChange={(event) => setName(event.target.value)}
          />
          <TextField
            label="Email"
            type="email"
            autoComplete="email"
            maxLength={254}
            required
            value={email}
            onChange={(event) => setEmail(event.target.value)}
          />
          <TextField
            label="Password"
            type="password"
            {...newPassword}
            hint="At least 8 characters."
            required
            value={password}
            onChange={(event) => setPassword(event.target.value)}
          />
        </Form>
      </Frame>
    );
  }

  const backToSignIn = <Link to={paths.signIn}>Back to sign in</Link>;

  function ForgotPassword() {
    const [email, setEmail] = useState("");
    const ask = useMutation({ mutationFn: () => config.requestReset(email) });
    return (
      <Frame
        title="Reset your password"
        description={words.forgotPassword ?? `Enter the email address you use for ${app}.`}
        links={backToSignIn}
      >
        {ask.isSuccess ? (
          <div className="accounts-form">
            <Notice tone="success">
              If {words.account ?? "an account"} uses {email}, a link to choose a new password is on
              its way. It works for an hour.
            </Notice>
          </div>
        ) : (
          <Form send={ask} label="Send the link">
            <TextField
              label="Email"
              type="email"
              autoComplete="email"
              autoFocus
              required
              value={email}
              onChange={(event) => setEmail(event.target.value)}
            />
          </Form>
        )}
      </Frame>
    );
  }

  function ResetPassword() {
    const session = useSession();
    const [search] = useSearchParams();
    const linked = search.get("token") ?? "";
    const [typed, setTyped] = useState("");
    const [password, setPassword] = useState("");
    const reset = useMutation({
      mutationFn: () => config.resetPassword(linked || typed.trim(), password),
      // The server has ended every session, this browser's among them.
      onSuccess: () => session.forget(),
    });
    return (
      <Frame title="Choose a new password" links={backToSignIn}>
        {reset.isSuccess ? (
          <div className="accounts-form">
            <Notice tone="success">
              Your password is changed, and you’re signed out everywhere.{" "}
              <Link to={paths.signIn}>Sign in with the new one.</Link>
            </Notice>
          </div>
        ) : (
          <Form send={reset} label="Change password">
            {!linked && (
              <TextField
                label="Reset token"
                hint="From the email we sent you."
                required
                value={typed}
                onChange={(event) => setTyped(event.target.value)}
              />
            )}
            <TextField
              label="New password"
              type="password"
              {...newPassword}
              hint="At least 8 characters."
              autoFocus
              required
              value={password}
              onChange={(event) => setPassword(event.target.value)}
            />
          </Form>
        )}
      </Frame>
    );
  }

  function VerifyEmail() {
    const session = useSession();
    const navigate = useNavigate();
    const [search] = useSearchParams();
    const token = search.get("token") ?? "";
    const verify = useMutation({
      mutationFn: config.verifyEmail,
      onSuccess: async () => {
        const account = await session.refresh();
        if (config.afterVerifying) navigate(config.afterVerifying(account), { replace: true });
      },
    });
    // A token works once, and StrictMode runs effects twice.
    const sent = useRef("");
    useEffect(() => {
      if (!token || sent.current === token) return;
      sent.current = token;
      verify.mutate(token);
    }, [token, verify]);
    return (
      <Frame title="Verify your email" links={<Link to={home}>Go to {app}</Link>}>
        <div className="accounts-form">
          {!token ? (
            <Notice tone="error">
              This link is missing its token. Open it from the email we sent you.
            </Notice>
          ) : verify.isError ? (
            <Notice tone="error">{errorMessage(verify.error)}</Notice>
          ) : verify.isSuccess ? (
            <Notice tone="success">Your email address is verified.</Notice>
          ) : (
            <Spinner label="Verifying your email" />
          )}
        </div>
      </Frame>
    );
  }

  /** What an app shows instead of itself until the account's email is verified. */
  function VerificationRequired({ account }: { account: Account }) {
    const session = useSession();
    const check = useMutation({ mutationFn: () => session.refresh() });
    const resend = useMutation({ mutationFn: () => config.requestVerification(account) });
    return (
      <Frame
        title="Verify your email"
        description={`Open the link we sent to ${account.email} to get started.`}
      >
        <div className="accounts-form">
          <Button variant="primary" busy={check.isPending} onClick={() => check.mutate()}>
            I’ve verified it
          </Button>
          <Button busy={resend.isPending} onClick={() => resend.mutate()}>
            Send the link again
          </Button>
          {resend.isSuccess && <Notice>A new link is on its way.</Notice>}
          {resend.isError && <Notice tone="error">{errorMessage(resend.error)}</Notice>}
          <Button variant="plain" onClick={() => void session.signOut()}>
            Sign out
          </Button>
        </div>
      </Frame>
    );
  }

  return { SignIn, SignUp, ForgotPassword, ResetPassword, VerifyEmail, VerificationRequired };
}
