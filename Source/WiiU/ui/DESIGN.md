# RMG Wii U UI: design tokens

Source of truth: `src/theme.cpp` (palette), `include/rmg_ui/theme.hpp` (tokens), `src/widgets.cpp` (focus ring).
Canvas: 1280 x 720 logical pixels, stretched to the TV framebuffer.

## Palette (charcoal base, N64 accents)

| Token | sRGB | Role |
| --- | --- | --- |
| background | 27, 28, 34 | Console base |
| surface | 38, 40, 49 | Panels and list rows |
| surfaceRaised | 56, 59, 72 | Focused or selected row fill |
| outline | 112, 117, 132 | Hairlines, empty slots, progress track |
| text | 244, 245, 247 | Primary text |
| textMuted | 184, 188, 200 | Secondary text |
| focus | 255, 255, 255 | Focus ring |
| n64Red | 220, 38, 38 | Logo bar, accent stripe |
| n64Blue | 37, 99, 235 | Logo bar, accent stripe |
| n64Green | 34, 197, 94 | Logo bar, accent stripe |
| n64Yellow | 250, 204, 21 | Logo bar, accent stripe |
| danger | 248, 113, 113 | Destructive actions |
| scrim | black at 62% alpha | Dims the frozen game frame behind menus |

Accent themes (`AccentTheme`). Three colors per theme: the fill (`accent`), the text drawn on the fill (`accentText`),
and the accent as text (`accentValue`, used for option values such as "On" or "< Grape >"). `accentValue` is
lightened until it reaches 4.5:1 on surfaceRaised.

| Theme | Accent fill | Text on fill | Accent as text (`accentValue`) |
| --- | --- | --- | --- |
| Grape | 123, 79, 209 | 255, 255, 255 | 178, 153, 228 |
| Jungle | 46, 158, 91 | 11, 15, 20 | 98, 182, 132 |
| Ice | 110, 195, 232 | 11, 15, 20 | 110, 195, 232 |
| Fire | 240, 129, 58 | 11, 15, 20 | 241, 139, 74 |

## Typography

- Titles: Press Start 2P (OFL), baked into the font atlas by `Source/WiiU/assets/tools/bake_font.py`.
- Body and labels: Rubik (OFL).
- Hint bar and metadata use the muted text role.

## Spacing and sizes

- Safe area: 64 px horizontal, 40 px vertical (`kSafeX`, `kSafeY`).
- Settings rows: 72 px tall, 12 px gap, 28 px horizontal padding (`kRowH`, `kRowGap`, `kRowPadX`).
- Browser rows: 56 px tall (`kRowHeight`).
- Main menu rows: 72 px tall, 16 px gap (`kMenuRowH`, `kMenuGap`).
- Focus ring: 3 px stroke, grows the focused row by 4 px (`kFocusThickness`, `kFocusGrow`).
- Motion: 0.12 s fast, 0.22 s base, 0.40 s slow. Reduced motion sets every duration to zero.

## Focus

The focused row gets the surfaceRaised fill and a 3 px white ring. White on surface is 14.68:1 and on background 16.99:1, so the ring passes the 3:1 non-text rule.

## Contrast (WCAG 2.x, computed by a script over the palette above)

| Foreground | Background | Ratio | Required | Result |
| --- | --- | --- | --- | --- |
| text | surface | 13.46:1 | 4.5:1 | pass |
| text | background | 15.58:1 | 4.5:1 | pass |
| text | surfaceRaised | 10.20:1 | 4.5:1 | pass |
| textMuted | surface | 7.74:1 | 4.5:1 | pass |
| textMuted | background | 8.95:1 | 4.5:1 | pass |
| textMuted | surfaceRaised | 5.86:1 | 4.5:1 | pass |
| focus | surface | 14.68:1 | 3:1 | pass |
| focus | background | 16.99:1 | 3:1 | pass |
| outline | surface | 3.19:1 | 3:1 | pass (outline was 1.95:1 before this change) |
| white | accent Grape | 5.41:1 | 4.5:1 | pass |
| text on dark | accent Jungle | 5.64:1 | 4.5:1 | pass |
| text on dark | accent Ice | 9.73:1 | 4.5:1 | pass |
| text on dark | accent Fire | 7.24:1 | 4.5:1 | pass |
| danger | surface | 5.31:1 | 4.5:1 | pass |
| n64Yellow | surface | 9.59:1 | 4.5:1 | pass |
| accentValue Grape | surfaceRaised | 4.54:1 | 4.5:1 | pass (was 2.06:1 with the fill color) |
| accentValue Jungle | surfaceRaised | 4.53:1 | 4.5:1 | pass |
| accentValue Fire | surfaceRaised | 4.52:1 | 4.5:1 | pass |
| accentValue Ice | surfaceRaised | 5.63:1 | 4.5:1 | pass |
| controller label on Blue (A) | dark 10, 12, 18 or text | 4.74:1 (text) | 4.5:1 | pass (best of the two) |
| controller label on Green (B) | dark 10, 12, 18 | 8.58:1 | 4.5:1 | pass |
| controller label on Yellow (C) | dark 10, 12, 18 | 12.77:1 | 4.5:1 | pass |
| controller label on textMuted (L, R) | dark 10, 12, 18 | 10.30:1 | 4.5:1 | pass |
| label chip text on surface | | 13.46:1 | 4.5:1 | pass |
| label chip outline on surface | | 3.19:1 | 3:1 | pass |

## Controller diagram (Controls screen)

Button labels are measured with `TextRenderer::width()`. Labels that fit inside a button are centered on it, using
whichever of the dark or light text colors has the higher contrast. Labels that do not fit sit on a surface chip
(10 px horizontal, 4 px vertical padding, 10 px gap from the button) placed beside the button. `SELECT` is shown as
`SEL`. The chip positions were checked for overlaps using the bundled Rubik font at 24 px (widths measured with PIL, not the baked atlas).

## Dialogs

Dialog messages wrap to at most two lines (word wrap by measured width) and are truncated with "..." only if a
single word is too long.

## Known gaps

- Settings crash (`Unsupported vertex format: 04`, signal 5): not reproduced on the patched gx2gl build in 6 of 6
  A/B runs and in the 4-run full sweep (no crash). The cause is in gx2gl (fetch-shader and buffer lifetime), see the
  patch under Source/WiiU/patches. The patch is applied by the build, so this may change with other gx2gl patches.
- In-game overlay: the demo has no stand-in game frame on device, so the backdrop is the solid dim background. A
  stand-in texture rendered a flat red backdrop on device, cause not identified. The real game frame is supplied
  through `UiHost::gameFrameTexture()`.
- Icons: the UI uses no emoji or icon font; controller hints are text.
