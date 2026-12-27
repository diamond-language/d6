import { type ReactNode, useState } from "react";
import {
  AuthLayout,
  Avatar,
  Badge,
  Button,
  buttonClass,
  Card,
  Checkbox,
  ConfirmDialog,
  CopyButton,
  Dialog,
  EmptyState,
  Footer,
  IconButton,
  Notice,
  PageHeader,
  SelectField,
  Spinner,
  TextArea,
  TextField,
  ThemeToggle,
  type Tone,
} from "../lib/ui/browser/ui";

const themes = ["goblin", "pheint", "skindicate", "summit", "whatup"];
const tones: Tone[] = ["neutral", "info", "success", "warning", "error"];

/** Every theme beside the others, each in a frame. */
export function SideBySide({ page }: { page: string }) {
  return (
    <div className="gallery-frames">
      {themes.map((theme) => (
        <figure key={theme}>
          <figcaption>
            <a href={`?theme=${theme}&page=${page}`}>{theme}</a>
          </figcaption>
          <iframe title={theme} src={`?theme=${theme}&page=${page}`} />
        </figure>
      ))}
    </div>
  );
}

function Sample({ title, children }: { title: string; children: ReactNode }) {
  return (
    <section className="gallery-sample">
      <h2>{title}</h2>
      {children}
    </section>
  );
}

function Plus() {
  return (
    <svg width="18" height="18" viewBox="0 0 24 24" aria-hidden="true">
      <path d="M12 5v14M5 12h14" stroke="currentColor" strokeWidth="2" strokeLinecap="round" />
    </svg>
  );
}

export function Gallery({ theme, page }: { theme: string; page: "components" | "auth" }) {
  return page === "auth" ? <AuthSample theme={theme} /> : <Components theme={theme} />;
}

function AuthSample({ theme }: { theme: string }) {
  return (
    <AuthLayout
      brand={<strong>{theme}</strong>}
      art={<strong>{theme}</strong>}
      title="Welcome back"
      description="Sign in to pick up where you left off."
      corner={<ThemeToggle />}
      footer={<Footer>The line at the bottom of every page.</Footer>}
    >
      <form className="gallery-form">
        <TextField label="Email" type="email" autoComplete="off" />
        <TextField label="Password" type="password" error="That password doesn’t match." />
        <Button variant="primary" type="submit">
          Sign in
        </Button>
      </form>
    </AuthLayout>
  );
}

function Components({ theme }: { theme: string }) {
  const [open, setOpen] = useState<"dialog" | "confirm" | null>(null);
  const close = () => setOpen(null);
  return (
    <main className="gallery-page">
      <PageHeader
        above={<a href="?">All themes</a>}
        title={theme}
        subtitle="Every component, in this theme."
        actions={
          <Button variant="primary">
            <Plus /> New thing
          </Button>
        }
      />

      <Sample title="Buttons">
        <div className="ui-actions">
          <Button variant="primary">Primary</Button>
          <Button>Secondary</Button>
          <Button variant="danger">Danger</Button>
          <Button variant="plain">Plain</Button>
          <a className={buttonClass()} href="?">
            All themes
          </a>
        </div>
        <div className="ui-actions">
          <Button variant="primary" small>
            Small
          </Button>
          <Button small>Small</Button>
          <Button variant="primary" busy>
            Saving
          </Button>
          <Button disabled>Disabled</Button>
          <IconButton label="Add">
            <Plus />
          </IconButton>
          <IconButton label="Add" small>
            <Plus />
          </IconButton>
          <CopyButton value="copied from the gallery" />
          <ThemeToggle />
        </div>
      </Sample>

      <Sample title="Fields">
        <TextField label="Name" placeholder="Ada Lovelace" hint="As other people will see it." />
        <TextField label="Email" defaultValue="ada@" error="That isn’t an email address." />
        <SelectField label="Role">
          <option>Member</option>
          <option>Owner</option>
        </SelectField>
        <TextArea label="About" defaultValue="A few words." />
        <Checkbox label="Remind me" hint="A day before it starts." defaultChecked />
      </Sample>

      <Sample title="Notices">
        {tones.map((tone) => (
          <Notice key={tone} tone={tone}>
            A notice in the {tone} tone.
          </Notice>
        ))}
        <Notice onDismiss={() => {}}>This one can be dismissed.</Notice>
      </Sample>

      <Sample title="Badges and people">
        <div className="ui-actions">
          {tones.map((tone) => (
            <Badge key={tone} tone={tone}>
              {tone}
            </Badge>
          ))}
        </div>
        <div className="ui-actions">
          {["Ada Lovelace", "Grace Hopper", "Alan Turing", "Katherine Johnson", "Linus"].map(
            (name) => (
              <Avatar key={name} name={name} />
            ),
          )}
          <Avatar name="Ada Lovelace" size="small" />
          <Avatar name="Ada Lovelace" size="large" />
          <Avatar name="Spring launch" size="large" square />
        </div>
      </Sample>

      <Sample title="Cards">
        <Card title="A card" actions={<Button small>Edit</Button>}>
          <p>
            Text in a card, with <a href="?">the other themes</a> linked.
          </p>
        </Card>
        <EmptyState
          title="Nothing here yet"
          action={<Button variant="primary">Add the first</Button>}
        >
          An empty list says why it’s empty and what to do next.
        </EmptyState>
        <Spinner />
      </Sample>

      <Sample title="Dialogs">
        <div className="ui-actions">
          <Button onClick={() => setOpen("dialog")}>Open a dialog</Button>
          <Button onClick={() => setOpen("confirm")}>Ask to confirm</Button>
        </div>
      </Sample>
      <Dialog title="New thing" open={open === "dialog"} onClose={close}>
        <form
          className="gallery-form"
          onSubmit={(event) => {
            event.preventDefault();
            close();
          }}
        >
          <TextField label="Name" autoFocus />
          <Button variant="primary" type="submit">
            Create
          </Button>
        </form>
      </Dialog>
      <ConfirmDialog
        title="Delete this thing?"
        open={open === "confirm"}
        onClose={close}
        onConfirm={close}
        confirmLabel="Delete it"
        confirmText="thing"
      >
        It can’t be brought back.
      </ConfirmDialog>
      <Footer>
        The <a href="?">line</a> at the bottom of every page.
      </Footer>
    </main>
  );
}
