// The shared components, from the d6 `ui` cut: copy them, don't edit them here. ui.css styles them, and the
// app's CSS variables theme them. They set no style attributes, so they work under a `style-src 'self'` CSP.
import {
  type ComponentProps,
  type ReactNode,
  useEffect,
  useId,
  useRef,
  useState,
  useSyncExternalStore,
} from "react";

export type Tone = "neutral" | "info" | "success" | "warning" | "error";

export function cx(...names: (string | false | null | undefined)[]) {
  return names.filter(Boolean).join(" ");
}

function Cross() {
  return (
    <svg width="18" height="18" viewBox="0 0 24 24" aria-hidden="true">
      <path d="M6 6l12 12M18 6L6 18" stroke="currentColor" strokeWidth="2" strokeLinecap="round" />
    </svg>
  );
}

// ---- Buttons

type ButtonLook = { variant?: "primary" | "secondary" | "danger" | "plain"; small?: boolean };

/** The classes of a Button, for a link or a file input's label that should look like one. */
export function buttonClass({ variant = "secondary", small }: ButtonLook = {}, extra?: string) {
  return cx("ui-button", `ui-button-${variant}`, small && "ui-button-small", extra);
}

/** A button. `busy` disables it and shows a spinner while its action runs. */
export function Button({
  variant,
  small,
  busy,
  className,
  children,
  disabled,
  type = "button",
  ...rest
}: ComponentProps<"button"> & ButtonLook & { busy?: boolean }) {
  return (
    <button
      type={type}
      className={buttonClass({ variant, small }, className)}
      disabled={disabled || busy}
      aria-busy={busy || undefined}
      {...rest}
    >
      {busy && <span className="ui-spinner" aria-hidden="true" />}
      {children}
    </button>
  );
}

/** A square button holding only an icon. `label` names it for screen readers and as a tooltip. */
export function IconButton({
  label,
  small,
  className,
  type = "button",
  ...rest
}: ComponentProps<"button"> & { label: string; small?: boolean }) {
  return (
    <button
      type={type}
      className={cx("ui-icon-button", small && "ui-icon-button-small", className)}
      aria-label={label}
      title={label}
      {...rest}
    />
  );
}

/** A button that copies `value` and says so for a moment. */
export function CopyButton({ value, label = "Copy" }: { value: string; label?: string }) {
  const [copied, setCopied] = useState(false);
  useEffect(() => {
    if (!copied) return;
    const timer = window.setTimeout(() => setCopied(false), 1_500);
    return () => window.clearTimeout(timer);
  }, [copied]);
  async function copy() {
    try {
      await navigator.clipboard.writeText(value);
      setCopied(true);
    } catch {
      // The browser refused the clipboard. The value is on screen to select.
    }
  }
  return (
    <Button small onClick={copy}>
      <span aria-live="polite">{copied ? "Copied" : label}</span>
    </Button>
  );
}

// ---- Fields

type FieldText = { label: ReactNode; hint?: ReactNode; error?: string | null };

// What ties a control to its label, hint and error.
function useField({ hint, error }: Pick<FieldText, "hint" | "error">, givenId?: string) {
  const ownId = useId();
  const id = givenId ?? ownId;
  const described = error ? `${id}-error` : hint ? `${id}-hint` : undefined;
  return { id, "aria-describedby": described, "aria-invalid": error ? true : undefined };
}

function Field({
  id,
  label,
  hint,
  error,
  children,
}: FieldText & { id: string; children: ReactNode }) {
  return (
    <div className="ui-field">
      <label htmlFor={id}>{label}</label>
      {children}
      {hint && !error && (
        <p className="ui-hint" id={`${id}-hint`}>
          {hint}
        </p>
      )}
      {error && (
        <p className="ui-field-error" id={`${id}-error`} role="alert">
          {error}
        </p>
      )}
    </div>
  );
}

/** A labelled input. An `error` replaces the hint and marks the input invalid. */
export function TextField({
  label,
  hint,
  error,
  className,
  id,
  ...rest
}: FieldText & ComponentProps<"input">) {
  const field = useField({ hint, error }, id);
  return (
    <Field id={field.id} label={label} hint={hint} error={error}>
      <input {...field} className={cx("ui-input", className)} {...rest} />
    </Field>
  );
}

/** A labelled multi-line input, like TextField. */
export function TextArea({
  label,
  hint,
  error,
  className,
  id,
  ...rest
}: FieldText & ComponentProps<"textarea">) {
  const field = useField({ hint, error }, id);
  return (
    <Field id={field.id} label={label} hint={hint} error={error}>
      <textarea {...field} className={cx("ui-input", className)} {...rest} />
    </Field>
  );
}

/** A labelled native select, with its `<option>`s as children. */
export function SelectField({
  label,
  hint,
  error,
  className,
  id,
  ...rest
}: FieldText & ComponentProps<"select">) {
  const field = useField({ hint, error }, id);
  return (
    <Field id={field.id} label={label} hint={hint} error={error}>
      <select {...field} className={cx("ui-input", className)} {...rest} />
    </Field>
  );
}

/** A checkbox with its label beside it. */
export function Checkbox({
  label,
  hint,
  id,
  ...rest
}: Omit<ComponentProps<"input">, "type"> & { label: ReactNode; hint?: ReactNode }) {
  const field = useField({ hint }, id);
  return (
    <div className="ui-check">
      <input {...field} type="checkbox" {...rest} />
      <div>
        <label htmlFor={field.id}>{label}</label>
        {hint && (
          <span className="ui-hint" id={`${field.id}-hint`}>
            {hint}
          </span>
        )}
      </div>
    </div>
  );
}

// ---- Messages and status

/** A message in the page. An error is announced at once, the other tones when the reader is idle. */
export function Notice({
  tone = "info",
  children,
  onDismiss,
}: {
  tone?: Tone;
  children: ReactNode;
  onDismiss?: () => void;
}) {
  return (
    <div
      className={cx("ui-notice", `ui-tone-${tone}`)}
      role={tone === "error" ? "alert" : "status"}
    >
      <div>{children}</div>
      {onDismiss && (
        <button
          type="button"
          className="ui-notice-dismiss"
          aria-label="Dismiss"
          onClick={onDismiss}
        >
          <Cross />
        </button>
      )}
    </div>
  );
}

/** A small label for a state or a role. */
export function Badge({ tone = "neutral", children }: { tone?: Tone; children: ReactNode }) {
  return <span className={cx("ui-badge", `ui-tone-${tone}`)}>{children}</span>;
}

/** A spinner in the middle of whatever is loading. */
export function Spinner({ label = "Loading" }: { label?: string }) {
  return (
    <div className="ui-loading" role="status">
      <span className="ui-spinner" aria-hidden="true" />
      <span className="ui-sr-only">{label}</span>
    </div>
  );
}

/** What a list shows when it has nothing in it: why, and what to do next. */
export function EmptyState({
  title,
  children,
  action,
}: {
  title: string;
  children?: ReactNode;
  action?: ReactNode;
}) {
  return (
    <div className="ui-empty">
      <h2>{title}</h2>
      {children && <p>{children}</p>}
      {action}
    </div>
  );
}

// ---- People

// The same name always gets the same one of ui.css's twelve hues.
function hueOf(name: string) {
  return (
    Array.from(name).reduce((sum, ch) => (sum * 31 + (ch.codePointAt(0) ?? 0)) % 9_973, 7) % 12
  );
}

/** Someone's picture, or their initials on a color that follows their name. Put the name beside it. */
export function Avatar({
  name,
  src,
  size = "normal",
  square,
}: {
  name: string;
  src?: string | null;
  size?: "small" | "normal" | "large";
  square?: boolean;
}) {
  const initials = name
    .trim()
    .split(/\s+/)
    .slice(0, 2)
    .map((word) => Array.from(word)[0])
    .join("")
    .toUpperCase();
  return (
    <span
      className={cx(
        "ui-avatar",
        `ui-hue-${hueOf(name)}`,
        size !== "normal" && `ui-avatar-${size}`,
        square && "ui-avatar-square",
      )}
      aria-hidden="true"
    >
      {src ? <img src={src} alt="" /> : initials || "?"}
    </span>
  );
}

// ---- Page pieces

/** The top of a page. `above` is for a breadcrumb, `actions` for buttons at the far end. */
export function PageHeader({
  title,
  subtitle,
  above,
  actions,
}: {
  title: ReactNode;
  subtitle?: ReactNode;
  above?: ReactNode;
  actions?: ReactNode;
}) {
  return (
    <header className="ui-page-header">
      <div>
        {above}
        <h1>{title}</h1>
        {subtitle && <p className="ui-subtitle">{subtitle}</p>}
      </div>
      {actions && <div className="ui-actions">{actions}</div>}
    </header>
  );
}

/** A panel, with an optional heading and buttons across its top. */
export function Card({
  title,
  actions,
  children,
  className,
}: {
  title?: ReactNode;
  actions?: ReactNode;
  children: ReactNode;
  className?: string;
}) {
  return (
    <section className={cx("ui-card", className)}>
      {(title || actions) && (
        <div className="ui-card-heading">
          {title && <h2>{title}</h2>}
          {actions}
        </div>
      )}
      {children}
    </section>
  );
}

/** The line at the bottom of every page. */
export function Footer({ children }: { children: ReactNode }) {
  return <footer className="ui-footer">{children}</footer>;
}

/** The frame of a signed-out page. `art` fills the side panel, and a phone shows `brand` instead. */
export function AuthLayout({
  brand,
  art,
  title,
  description,
  children,
  footer,
  corner,
}: {
  brand: ReactNode;
  art: ReactNode;
  title: string;
  description?: ReactNode;
  children?: ReactNode;
  footer?: ReactNode;
  /** Sits in the top right corner: a `ThemeToggle`, say. */
  corner?: ReactNode;
}) {
  return (
    <main className="ui-auth">
      <div className="ui-auth-art">{art}</div>
      <div className="ui-auth-content">
        {corner && <div className="ui-auth-corner">{corner}</div>}
        <div className="ui-auth-card">
          <div className="ui-auth-brand">{brand}</div>
          <h1>{title}</h1>
          {description && <p className="ui-subtitle">{description}</p>}
          {children}
          {footer}
        </div>
      </div>
    </main>
  );
}

// ---- Light and dark

type Theme = "light" | "dark";
const THEME_KEY = "theme";
const THEME_CHANGED = "ui-theme-changed";

const systemPrefersDark = () => window.matchMedia("(prefers-color-scheme: dark)");

function systemTheme(): Theme {
  return systemPrefersDark().matches ? "dark" : "light";
}

function chosenTheme(): Theme | null {
  const chosen = localStorage.getItem(THEME_KEY);
  return chosen === "light" || chosen === "dark" ? chosen : null;
}

function currentTheme(): Theme {
  return chosenTheme() ?? systemTheme();
}

function showTheme() {
  const chosen = chosenTheme();
  if (chosen) document.documentElement.dataset.colorScheme = chosen;
  else delete document.documentElement.dataset.colorScheme;
  // A phone colors the bar around the page by these.
  const page = getComputedStyle(document.body).backgroundColor;
  for (const meta of document.querySelectorAll('meta[name="theme-color"]')) {
    meta.setAttribute("content", page);
  }
  window.dispatchEvent(new Event(THEME_CHANGED));
}

/**
 * Shows the theme the person chose with `ThemeToggle`, or the system's until they choose, and keeps up
 * with a change in either. Call it once, before the first render, so the page never starts in the wrong one.
 */
export function startTheme() {
  showTheme();
  systemPrefersDark().addEventListener("change", showTheme);
  window.addEventListener("storage", (event) => {
    if (event.key === THEME_KEY || event.key === null) showTheme();
  });
}

function onThemeChange(changed: () => void) {
  window.addEventListener(THEME_CHANGED, changed);
  return () => window.removeEventListener(THEME_CHANGED, changed);
}

/** Switches between light and dark. Choosing what the system has goes back to following the system. */
export function ThemeToggle({ className }: { className?: string }) {
  const theme = useSyncExternalStore(onThemeChange, currentTheme);
  const other = theme === "dark" ? "light" : "dark";

  function choose() {
    if (other === systemTheme()) localStorage.removeItem(THEME_KEY);
    else localStorage.setItem(THEME_KEY, other);
    showTheme();
  }

  return (
    <IconButton label={`Switch to the ${other} theme`} className={className} onClick={choose}>
      <svg width="18" height="18" viewBox="0 0 24 24" fill="none" aria-hidden="true">
        <path
          d={
            theme === "dark"
              ? "M12 8a4 4 0 1 0 0 8 4 4 0 0 0 0-8M12 2v2M12 20v2M4.9 4.9l1.4 1.4M17.7 17.7l1.4 1.4M2 12h2M20 12h2M4.9 19.1l1.4-1.4M17.7 6.3l1.4-1.4"
              : "M20.5 14.5A8.5 8.5 0 0 1 9.5 3.5a8.5 8.5 0 1 0 11 11z"
          }
          stroke="currentColor"
          strokeWidth="2"
          strokeLinecap="round"
          strokeLinejoin="round"
        />
      </svg>
    </IconButton>
  );
}

// ---- Dialogs

/** The fields a dialog starts in: text and choices, not checkboxes or files. */
const TYPED_IN =
  "input:not([type=hidden], [type=checkbox], [type=radio], [type=file], [readonly], :disabled), textarea:not([readonly], :disabled), select:not(:disabled)";

/**
 * A modal on the native <dialog>, which keeps the focus inside, closes on Escape and gives the focus back.
 * Clicking outside closes it too. Either keep it mounted and set `open`, or mount it only while it is open.
 */
export function Dialog({
  title,
  open = true,
  onClose,
  wide,
  children,
}: {
  title: ReactNode;
  open?: boolean;
  onClose: () => void;
  wide?: boolean;
  children: ReactNode;
}) {
  const ref = useRef<HTMLDialogElement>(null);
  const titleId = useId();
  // A click counts as outside only if it began there: selecting text can end past the edge.
  const pressedOutside = useRef(false);
  useEffect(() => {
    const dialog = ref.current;
    if (!dialog) return;
    if (open && !dialog.open) {
      dialog.showModal();
      // The browser would start on the close button. Start where the typing goes, if there is any.
      dialog.querySelector<HTMLElement>(TYPED_IN)?.focus({ preventScroll: true });
    }
    if (!open && dialog.open) dialog.close();
  }, [open]);
  function isOutside(event: { target: EventTarget; clientX: number; clientY: number }) {
    const dialog = ref.current;
    if (!dialog || event.target !== dialog) return false;
    const { left, right, top, bottom } = dialog.getBoundingClientRect();
    const beside = event.clientX < left || event.clientX > right;
    return beside || event.clientY < top || event.clientY > bottom;
  }
  return (
    // biome-ignore lint/a11y/useKeyWithClickEvents: Escape closes a <dialog> natively; this adds closing it from outside.
    <dialog
      ref={ref}
      className={cx("ui-dialog", wide && "ui-dialog-wide")}
      aria-labelledby={titleId}
      onClose={() => {
        // Closing it by setting `open` to false ends up here as well, and the app knows about that.
        if (open) onClose();
      }}
      onPointerDown={(event) => {
        pressedOutside.current = isOutside(event);
      }}
      onClick={(event) => {
        if (pressedOutside.current && isOutside(event)) ref.current?.close();
        pressedOutside.current = false;
      }}
    >
      {open && (
        <>
          <header className="ui-dialog-heading">
            <h2 id={titleId}>{title}</h2>
            <IconButton label="Close" onClick={() => ref.current?.close()}>
              <Cross />
            </IconButton>
          </header>
          {children}
        </>
      )}
    </dialog>
  );
}

type ConfirmProps = {
  onClose: () => void;
  onConfirm: () => void;
  confirmLabel: string;
  confirmText?: string;
  busy?: boolean;
  error?: string | null;
  children: ReactNode;
};

/** Asks before something that can't be undone. `confirmText` makes the person type it first. */
export function ConfirmDialog({
  title,
  open = true,
  ...rest
}: ConfirmProps & { title: ReactNode; open?: boolean }) {
  return (
    <Dialog title={title} open={open} onClose={rest.onClose}>
      <ConfirmBody {...rest} />
    </Dialog>
  );
}

// Mounted only while the dialog is open, so what was typed is gone the next time.
function ConfirmBody({
  onClose,
  onConfirm,
  confirmLabel,
  confirmText,
  busy,
  error,
  children,
}: ConfirmProps) {
  const [typed, setTyped] = useState("");
  const ready = !confirmText || typed === confirmText;
  return (
    <div className="ui-confirm">
      <div>{children}</div>
      {confirmText && (
        <TextField
          label={`Type ${confirmText} to confirm`}
          value={typed}
          onChange={(event) => setTyped(event.target.value)}
          autoComplete="off"
        />
      )}
      {error && <Notice tone="error">{error}</Notice>}
      <div className="ui-actions ui-actions-end">
        <Button onClick={onClose}>Cancel</Button>
        <Button variant="danger" busy={busy} disabled={!ready} onClick={onConfirm}>
          {confirmLabel}
        </Button>
      </div>
    </div>
  );
}
