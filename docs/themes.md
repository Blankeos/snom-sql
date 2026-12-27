# Themes

Plain, Ink, Fjord, Moss, Dusk and Plum each have a light and a dark side. Pick one in Settings (`⌘,`), or type “theme” in the palette (`⌘K`) to see each one as you move over it. **System** follows the Mac, and changes with it.

## Make your own

**Make a theme** in Settings writes the colours you are looking at to a file, opens it, and wears it. Save the file and the window changes with it.

```
name: Mint
corners: round

light
  background: #F7FCFA
  text: #10231D
  accent: #0B7A5C

dark
  background: #0F1A17
  text: #E4F2ED
  accent: #6FE0BC
```

Those three colours are enough for a side: everything else is mixed from them. Leave out `light` and `dark` to use the same colours for both.

| | |
| --- | --- |
| `background`, `text`, `accent` | Needed |
| `sidebar` | A tone beside the background when left out |
| `number`, `string`, `time`, `keyword` | Values and SQL |
| `good`, `warning`, `danger` | Development, staging and changes, production and faults |
| `corners` | `square`, `small`, `usual` or `round` |

Colours are written `#1B6E8C` or `#18C`. A line that starts with `#` and a space is a note.

Files live in `~/Library/Application Support/snom-sql/themes`, one theme each, ending in `.txt`. When one is wrong, Settings says which line and why, and the last good look stays until it is mended. Text that would be hard to read on its background counts as wrong.
