// Turns icons of Phosphor (MIT) into triangles, for systems without Apple's symbols: node scripts/icons.mjs ASSETS_FOLDER EARCUT.js > face/icons.blood
import { readFileSync } from "node:fs";
import { pathToFileURL } from "node:url";
import { triangles } from "./triangles.mjs";
const [folder, cutter] = process.argv.slice(2);
const { default: earcut } = await import(pathToFileURL(cutter));

// The name the app uses, and what stands for it. Small ones are bold, so that they are not fainter than the rest.
const ICONS = [
  ["xmark", "x", "bold"], ["plus", "plus", "bold"], ["minus", "minus", "bold"], ["chevron.down", "caret-down", "bold"], ["chevron.up", "caret-up", "bold"], ["chevron.right", "caret-right", "bold"], ["chevron.left", "caret-left", "bold"], ["chevron.up.chevron.down", "caret-up-down", "bold"],
  ["ellipsis", "dots-three", "bold"], ["key", "key"], ["key.fill", "key", "fill"], ["map", "map-trifold"], ["sparkles", "sparkle"], ["link", "link"], ["eye", "eye"], ["eye.slash", "eye-slash"], ["exclamationmark.circle.fill", "warning-circle", "fill"], ["exclamationmark.triangle", "warning"],
  ["doc.on.doc", "copy"], ["checkmark.circle.fill", "check-circle", "fill"], ["checkmark", "check", "bold"], ["trash", "trash"], ["pencil", "pencil-simple"], ["tablecells", "table"], ["sidebar.left", "sidebar-simple"], ["magnifyingglass", "magnifying-glass", "bold"], ["line.3.horizontal.decrease", "funnel-simple", "bold"], ["line.3.horizontal", "list", "bold"],
  ["gearshape", "gear-six"], ["arrow.up.right", "arrow-up-right", "bold"], ["tray.full", "tray"], ["square.stack.3d.up", "stack"], ["square.and.arrow.down", "download-simple"], ["slider.horizontal.3", "sliders-horizontal"], ["plus.square.on.square", "copy-simple"], ["folder", "folder"], ["clock.arrow.circlepath", "clock-counter-clockwise"],
  ["circle.fill", "circle", "fill"], ["arrow.up.left.and.arrow.down.right", "arrows-out-simple"], ["arrow.up.doc", "file-arrow-up"], ["arrow.down.to.line", "arrow-line-down"], ["arrow.clockwise", "arrow-clockwise"], ["play.fill", "play", "fill"],
  ["point.3.connected.trianglepath.dotted", "graph"], ["square.and.arrow.up", "export"], ["wand.and.stars", "magic-wand"],
];

let out = `/// Icons as triangles, for systems that do not have Apple's symbols. Made by scripts/icons.mjs from Phosphor Icons (MIT); see docs/credits.md.
namespace snom

/// Written like the logos: see \`logo_of\`. Empty for a name that has none.
pub fn icon_of(name: str) -> str {
    match name {
`;
for (const [name, file, weight = "regular"] of ICONS) {
  const svg = readFileSync(`${folder}/${weight}/${file}${weight === "regular" ? "" : "-" + weight}.svg`, "utf8");
  const [text, count] = triangles([...svg.matchAll(/<path d="([^"]+)"/g)].map((m) => m[1]).join(""), earcut, 256);
  console.error(name, count);
  out += `        "${name}" => "${text}"\n`;
}
process.stdout.write(out + `        _ => ""\n    }\n}\n`);
