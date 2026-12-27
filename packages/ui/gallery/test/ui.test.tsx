import { act, fireEvent, render, screen } from "@testing-library/react";
import userEvent from "@testing-library/user-event";
import { vi } from "vitest";
import {
  Avatar,
  Button,
  buttonClass,
  Checkbox,
  ConfirmDialog,
  Dialog,
  Notice,
  startTheme,
  TextField,
  ThemeToggle,
} from "../../lib/ui/browser/ui";
import { Gallery } from "../Gallery";
import { system } from "./setup";

describe("Button", () => {
  it("doesn't submit a form unless told to, and can't be pressed while busy", async () => {
    const press = vi.fn();
    render(
      <Button busy onClick={press}>
        Save
      </Button>,
    );
    const button = screen.getByRole("button", { name: "Save" });
    expect(button).toHaveAttribute("type", "button");
    expect(button).toHaveAttribute("aria-busy", "true");
    await userEvent.click(button);
    expect(press).not.toHaveBeenCalled();
  });

  it("lends its look to a link", () => {
    expect(buttonClass({ variant: "primary", small: true }, "wide")).toBe(
      "ui-button ui-button-primary ui-button-small wide",
    );
  });
});

describe("Fields", () => {
  it("describes an input by its hint, then by its error", () => {
    const { rerender } = render(<TextField label="Email" hint="We never share it." />);
    const input = screen.getByLabelText("Email");
    expect(input).toHaveAccessibleDescription("We never share it.");
    expect(input).toBeValid();
    rerender(<TextField label="Email" hint="We never share it." error="Not an address." />);
    expect(input).toHaveAccessibleDescription("Not an address.");
    expect(input).toBeInvalid();
    expect(screen.getByRole("alert")).toHaveTextContent("Not an address.");
  });

  it("ticks a checkbox from its label", async () => {
    render(<Checkbox label="Remind me" hint="A day before." />);
    await userEvent.click(screen.getByText("Remind me"));
    expect(screen.getByRole("checkbox", { name: "Remind me" })).toBeChecked();
  });
});

describe("Notice", () => {
  it("announces an error at once and anything else politely", () => {
    render(
      <>
        <Notice tone="error">Broken</Notice>
        <Notice tone="success">Saved</Notice>
      </>,
    );
    expect(screen.getByRole("alert")).toHaveTextContent("Broken");
    expect(screen.getByRole("status")).toHaveTextContent("Saved");
  });
});

describe("Avatar", () => {
  it("shows two initials and keeps a name's color", () => {
    const { container, rerender } = render(<Avatar name="ada king lovelace" />);
    const color = container.firstElementChild!.className;
    expect(container).toHaveTextContent("AK");
    rerender(<Avatar name="Someone Else" />);
    rerender(<Avatar name="ada king lovelace" />);
    expect(container.firstElementChild!.className).toBe(color);
  });

  it("copes with an empty name and one that starts with an emoji", () => {
    const { container, rerender } = render(<Avatar name="  " />);
    expect(container).toHaveTextContent("?");
    rerender(<Avatar name="🎸 band" />);
    expect(container).toHaveTextContent("🎸B");
  });
});

describe("Dialog", () => {
  it("starts in the first field to type in, not on the close button", () => {
    render(
      <Dialog title="New" onClose={vi.fn()}>
        <Checkbox label="Private" />
        <TextField label="Name" />
      </Dialog>,
    );
    expect(document.activeElement).toBe(screen.getByLabelText("Name"));
  });

  it("tells the app once when its close button is pressed", async () => {
    const onClose = vi.fn();
    render(
      <Dialog title="New" onClose={onClose}>
        Body
      </Dialog>,
    );
    expect(screen.getByRole("dialog", { name: "New" })).toBeInTheDocument();
    await userEvent.click(screen.getByRole("button", { name: "Close" }));
    expect(onClose).toHaveBeenCalledTimes(1);
  });

  it("doesn't tell the app about closing it itself", () => {
    const onClose = vi.fn();
    const { rerender } = render(
      <Dialog title="New" open onClose={onClose}>
        Body
      </Dialog>,
    );
    rerender(
      <Dialog title="New" open={false} onClose={onClose}>
        Body
      </Dialog>,
    );
    expect(screen.queryByText("Body")).not.toBeInTheDocument();
    expect(onClose).not.toHaveBeenCalled();
  });

  it("closes on a click outside, unless the press began inside", () => {
    const onClose = vi.fn();
    render(
      <Dialog title="New" onClose={onClose}>
        Body
      </Dialog>,
    );
    const dialog = screen.getByRole("dialog");
    dialog.getBoundingClientRect = () => new DOMRect(100, 100, 200, 200);
    fireEvent.pointerDown(dialog, { clientX: 150, clientY: 150 });
    fireEvent.click(dialog, { clientX: 10, clientY: 10 });
    expect(onClose).not.toHaveBeenCalled();
    fireEvent.pointerDown(dialog, { clientX: 10, clientY: 10 });
    fireEvent.click(dialog, { clientX: 10, clientY: 10 });
    expect(onClose).toHaveBeenCalledTimes(1);
  });
});

describe("ConfirmDialog", () => {
  it("waits for the word, and asks for it again the next time", async () => {
    const onConfirm = vi.fn();
    const dialog = (open: boolean) => (
      <ConfirmDialog
        title="Delete?"
        open={open}
        onClose={() => {}}
        onConfirm={onConfirm}
        confirmLabel="Delete"
        confirmText="summit"
      >
        Gone for good.
      </ConfirmDialog>
    );
    const { rerender } = render(dialog(true));
    expect(screen.getByRole("button", { name: "Delete" })).toBeDisabled();
    await userEvent.type(screen.getByLabelText("Type summit to confirm"), "summit");
    await userEvent.click(screen.getByRole("button", { name: "Delete" }));
    expect(onConfirm).toHaveBeenCalledTimes(1);
    rerender(dialog(false));
    rerender(dialog(true));
    expect(screen.getByRole("button", { name: "Delete" })).toBeDisabled();
  });
});

it("sets no style attributes, which a strict CSP would refuse", () => {
  const { container } = render(<Gallery theme="summit" page="components" />);
  expect(container.querySelectorAll("[style]")).toHaveLength(0);
});

describe("ThemeToggle", () => {
  const shown = () => document.documentElement.dataset.colorScheme;
  const toggle = () => screen.getByRole("button", { name: /^Switch to the/ });

  afterEach(() => {
    localStorage.clear();
    system.matches = false;
  });

  it("follows the system until someone chooses, and again once they choose the same", async () => {
    system.matches = true;
    startTheme();
    render(<ThemeToggle />);
    expect(shown()).toBeUndefined();
    expect(toggle()).toHaveAccessibleName("Switch to the light theme");

    await userEvent.click(toggle());
    expect(shown()).toBe("light");
    expect(localStorage.getItem("theme")).toBe("light");
    expect(toggle()).toHaveAccessibleName("Switch to the dark theme");

    await userEvent.click(toggle());
    expect(shown()).toBeUndefined();
    expect(localStorage.getItem("theme")).toBeNull();
  });

  it("starts with the choice from last time, and follows one made in another tab", () => {
    localStorage.setItem("theme", "dark");
    startTheme();
    render(<ThemeToggle />);
    expect(shown()).toBe("dark");

    localStorage.setItem("theme", "light");
    act(() => void window.dispatchEvent(new StorageEvent("storage", { key: "theme" })));
    expect(shown()).toBe("light");
    expect(toggle()).toHaveAccessibleName("Switch to the dark theme");
  });

  it("notices the system changing", () => {
    startTheme();
    render(<ThemeToggle />);
    expect(toggle()).toHaveAccessibleName("Switch to the dark theme");
    system.matches = true;
    act(() => void system.dispatchEvent(new Event("change")));
    expect(toggle()).toHaveAccessibleName("Switch to the light theme");
  });
});
