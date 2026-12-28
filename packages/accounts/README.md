# accounts

The browser side of [`heimdall`](https://cuts.rolld6.codes/cuts/heimdall): a session, a GraphQL
client and the pages for signing in and up, a forgotten password and verifying an email. An app
brings its own words and look.

The cut ships TypeScript and CSS files for a React app to copy, not an npm package and not d6
code. They need React 19, `react-router` 8, `@tanstack/react-query` 5, Vite, and the
[`ui`](https://cuts.rolld6.codes/cuts/ui) cut's files beside them.

## Installation

A project needs a `Cutfile` first: `facet new` creates one along with the project, and
`facet init` adds one to an existing directory (see the [package guide](https://github.com/diamond-language/d6/blob/main/docs/packages.md)).
Then, from the project directory:

```sh
facet add accounts ui
facet install
```

Copy the browser files into your web app, and copy them again whenever you update the cuts:

```sh
cp -r backend/cuts/ui/lib/ui/browser/. frontend/src/ui/
cp -r backend/cuts/accounts/lib/accounts/browser/. frontend/src/accounts/
```

A check in CI keeps the copy honest:
`diff -r backend/cuts/accounts/lib/accounts/browser frontend/src/accounts`.

Load `accounts/accounts.css` after `ui/ui.css` and before your own stylesheet.

## Requests

`request` runs a GraphQL operation as whoever is signed in. The operations are the typed documents
that GraphQL Code Generator's `graphql(...)` returns:

```ts
import { errorMessage, request, upload } from "./accounts/client";

const { note } = await request(NoteQuery, { id });
const { id } = await upload<{ id: string }>("/files", file, { headers: { "X-Name": "a.pdf" } });
```

Both throw an `ApiError`. Branch on its `code`: the server's, `NETWORK` when there was no usable
answer, or `INTERNAL`. `errorMessage(error)` is what to show. Requests go to this origin, or to
`VITE_API_URL`.

## The session

Make it once, in a module of its own:

```ts
import { request } from "./accounts/client";
import { createSession } from "./accounts/session";

export const { SessionProvider, useSession } = createSession<Account>({
  storageKey: "notes.session",
  loadAccount: async (signal) => (await request(MeQuery, {}, undefined, signal)).me,
  signOut: () => request(SignOutMutation),
});
```

`SessionProvider` goes inside the `QueryClientProvider` and the router. `useSession()` answers:

| Field                                     | What it is                                                             |
| ----------------------------------------- | ---------------------------------------------------------------------- |
| `signedIn`, `token`                       | Whether there is a session, and its token                              |
| `account`, `loading`, `error`             | Who is signed in, or why that isn't known                              |
| `expired`, `left`                         | The server ended the session, or the person did                        |
| `signIn(result)`, `signOut()`, `forget()` | Start and end it. `forget` is for when the server has ended it already |
| `setAccount(account)`, `refresh()`        | Put a changed account in place, or ask the server for it               |

- A session that ends on the server ends here: the next refused request clears it. `heimdall` refuses
  a wrong current password with the same code, so the session checks with `loadAccount` first.
- Signing in or out in one tab applies in the others.
- Signing out works without a connection.
- `pollEvery: (account) => (account.emailVerified ? false : 4000)` notices an email verified in
  another tab, for an app that stays closed until then.

A page that needs an account sends everyone else to sign in, and they come back to it afterwards:

```tsx
const session = useSession();
if (!session.signedIn) return <ToSignIn left={session.left} />;
```

For a link to sign in, `withReturn("/sign-in", location)` adds the way back.

## The pages

```tsx
import { createAccountPages, type FrameProps } from "./accounts/pages";

function Frame({ title, description, children, links }: FrameProps) {
  return (
    <AuthLayout brand={<Brand />} art={<Art />} title={title} description={description}>
      {children}
      {links && <p className="accounts-links">{links}</p>}
    </AuthLayout>
  );
}

export const { SignIn, SignUp, ForgotPassword, ResetPassword, VerifyEmail, VerificationRequired } =
  createAccountPages<Account>({
    app: "Notes",
    Frame,
    useSession,
    nameField: { label: "Your name", autoComplete: "name", maxLength: 80 },
    words: {
      signIn: { title: "Welcome back", description: "Sign in to get back to your notes." },
      signUp: { title: "Create your account" },
    },
    signIn: async (email, password) => (await request(SignInMutation, { email, password })).signIn,
    signUp: async (name, email, password) =>
      (await request(SignUpMutation, { name, email, password })).signUp,
    requestReset: (email) => request(RequestResetMutation, { email }),
    resetPassword: (token, newPassword) => request(ResetMutation, { token, newPassword }),
    verifyEmail: (token) => request(VerifyEmailMutation, { token }),
    requestVerification: () => request(RequestVerificationMutation),
  });
```

`signIn` and `signUp` answer `{ token, expiresAt, account }`. Route the pages at `/sign-in`,
`/sign-up` and `/forgot-password`, or give other `paths`; the links in your emails name
`/reset-password?token=…` and `/verify-email?token=…`. After signing in, people go to the page in
`?next=`, if it is on this site, or to `home`.

`VerifyEmail` says the address is verified, or goes where `afterVerifying(account)` says.
`VerificationRequired` is what to show instead of the app until then.

## Working on the cut

`package.json` and `test/` are for the tests, and aren't part of the published cut:

```sh
npm ci
npm test
npm run lint
```
