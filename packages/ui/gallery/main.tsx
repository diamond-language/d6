import { StrictMode } from "react";
import { createRoot } from "react-dom/client";
import "../lib/ui/browser/ui.css";
import "./themes/goblin.css";
import "./themes/pheint.css";
import "./themes/skindicate.css";
import "./themes/summit.css";
import "./themes/whatup.css";
import "./gallery.css";
import { startTheme } from "../lib/ui/browser/ui";
import { Gallery, SideBySide } from "./Gallery";

const root = document.getElementById("root");
if (!root) throw new Error("index.html has no #root element");

// ?theme=summit shows one theme. Without it, every theme is shown in a frame of its own, because the
// stylesheet's defaults are worked out from the variables on the page's root element.
const search = new URLSearchParams(window.location.search);
const theme = search.get("theme");
if (theme) document.documentElement.dataset.theme = theme;
const page = search.get("page") === "auth" ? "auth" : "components";

startTheme();
createRoot(root).render(
  <StrictMode>
    {theme ? <Gallery theme={theme} page={page} /> : <SideBySide page={page} />}
  </StrictMode>,
);
