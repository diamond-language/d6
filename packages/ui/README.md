# ui

React components and a stylesheet for a web app to copy, themed by one set of CSS variables.
Buttons, fields, dialogs, notices and the other plain parts work the same in every app, and
each app keeps its own colors, corners and type.

The cut ships two TypeScript and CSS files, not an npm package and not d6 code. They need
React 19 and nothing else.

## Installation

A project needs a `Cutfile` first: `facet new` creates one along with the project, and
`facet init` adds one to an existing directory (see the [package guide](https://github.com/diamond-language/d6/blob/main/docs/packages.md)).
Then, from the project directory:

```sh
facet add ui
facet install
```

This installs the cut into `cuts/ui/`. Copy the browser files into your web app, and copy
them again whenever you update the cut:

```sh
cp -r backend/cuts/ui/lib/ui/browser/. frontend/src/ui/
```

A check in CI keeps the copy honest: `diff -r backend/cuts/ui/lib/ui/browser frontend/src/ui`.

## Usage

Load the stylesheet before your own:

```ts
import "./ui/ui.css";
import "./styles.css";
```

Set the theme in your stylesheet. `light-dark()` gives a color for each mode, and an app with
one mode writes plain colors and `color-scheme: dark`:

```css
:root {
  color-scheme: light dark;
  --bg: light-dark(#f6f3ec, #181a17);
  --text: light-dark(#24221e, #ecebe5);
  --accent: light-dark(#2f6b4f, #6fbf93);
  /* ... and the rest of the list below */
}
```

Then use the components:

```tsx
import { Button, buttonClass, Dialog, Notice, TextField } from "./ui/ui";

<Button variant="primary" busy={saving} onClick={save}>Save</Button>
<Link className={buttonClass({ small: true })} to="/help">Help</Link>
<TextField label="Email" type="email" error={problem} />
{adding && <Dialog title="New project" onClose={close}>...</Dialog>}
```

## The theme

An app must set these colors:

| Variable                                    | What it colors                                                           |
| ------------------------------------------- | ------------------------------------------------------------------------ |
| `--bg`, `--surface`, `--sunken`             | The page, cards and controls on it, and wells and hovers                 |
| `--text`, `--muted`, `--line`               | Text, secondary text, and borders                                        |
| `--accent`, `--accent-ink`, `--accent-soft` | Links and main buttons, text on them, and a pale version for backgrounds |
| `--danger`, `--danger-ink`, `--danger-soft` | The same three for errors and deleting                                   |
| `--good`, `--warn`, `--info`                | Text of success, warning and information notices                         |
| `--good-soft`, `--warn-soft`, `--info-soft` | Their backgrounds                                                        |

These have defaults: `--accent-hover`, `--field` (a field's background), `--focus`, `--font`,
`--mono`, `--radius-small` (controls), `--radius` (cards and dialogs), `--control-height`,
`--control-weight`, `--shadow`, and `--space-1` to `--space-6` for gaps in your own styles.
Set them on `:root`, where the defaults are worked out.

Every rule in `ui.css` is in a cascade layer named `ui`, so any rule in your own unlayered CSS
wins, whatever its order or specificity. The class names start with `ui-`. An app can move over
one page at a time.

### A light and dark switch

An app with both modes follows the system until the person chooses. Start it before the first
render, and put the toggle where they'll find it:

```tsx
import { startTheme, ThemeToggle } from "./ui/ui";

startTheme();
createRoot(root).render(<App />);

<header>... <ThemeToggle /></header>
<AuthLayout corner={<ThemeToggle />} ...>
```

The choice is kept in the browser's `localStorage` under `theme`, and applies in every open tab.
Choosing what the system has goes back to following it. Any `<meta name="theme-color">` changes
to the page's background.

## The components

| Component                                               | Notes                                                                                                                                                                  |
| ------------------------------------------------------- | ---------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| `Button`, `IconButton`, `CopyButton`                    | `variant` is `primary`, `secondary` (the default), `danger` or `plain`. `busy` shows a spinner and stops a second press. `buttonClass(...)` gives a link the same look |
| `TextField`, `TextArea`, `SelectField`, `Checkbox`      | Take what the native element takes, plus `label`, `hint` and, except `Checkbox`, `error`. For a control with a label of its own, use the class `ui-input`              |
| `Dialog`, `ConfirmDialog`                               | On the native `<dialog>`. Keep it mounted and set `open`, or mount it only while it's open. `confirmText` makes the person type a word first                           |
| `Notice`, `Badge`                                       | `tone` is `neutral`, `info`, `success`, `warning` or `error`                                                                                                           |
| `Avatar`                                                | A picture (`src`), or initials on a color that follows the name                                                                                                        |
| `PageHeader`, `Card`, `EmptyState`, `Spinner`, `Footer` | The usual parts of a page                                                                                                                                              |
| `AuthLayout`                                            | The frame of a sign-in page: your `art` beside the form, or your `brand` above it on a phone. `corner` holds a `ThemeToggle`                                           |
| `ThemeToggle`, `startTheme`                             | Switches between light and dark; see "A light and dark switch"                                                                                                         |

The components set no `style` attributes, so they work under a `style-src 'self'` content
security policy.

## Working on the cut

`package.json` here is for the gallery and the tests, and isn't part of the published cut:

```sh
npm ci
npm run dev      # the gallery: every component in five themes side by side
npm test         # behavior, and the contrast of every theme (WCAG AA)
npm run lint
```

`gallery/themes/` holds the themes of the apps that use it.
