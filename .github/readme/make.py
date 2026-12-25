"""Draws the glass buttons and cards of README.md, for GitHub's light and dark theme. Run it after changing a text."""
from pathlib import Path

HERE = Path(__file__).parent
FONT = "font-family=\"-apple-system,BlinkMacSystemFont,'Segoe UI',Helvetica,Arial,sans-serif\""
LINE = 'fill="none" stroke="#141c28" stroke-width="2.4" stroke-linecap="round" stroke-linejoin="round"'
CARDS = [  # name, title, two lines of text, icon in a box of 36 x 36
    ("record", "Recording", "Every frame, with sound,", "in H.264 or ProRes",
     f'<circle cx="18" cy="18" r="9.5" {LINE}/><circle cx="18" cy="18" r="4.5" fill="#141c28"/>'),
    ("camera", "Free camera", "Fly through a demo,", "playing or paused",
     f'<path d="M18 8v20M8 18h20M15 11l3-3 3 3M15 25l3 3 3-3M11 15l-3 3 3 3M25 15l3 3-3 3" {LINE}/>'),
    ("path", "Camera paths", "Smooth flights through", "the points you save",
     f'<path d="M9 26C17 26 14 11 26 11" {LINE}/><g fill="#141c28"><circle cx="9.5" cy="26" r="3.2"/><circle cx="26.5" cy="11" r="3.2"/></g>'),
    ("hud", "HUD control", "Everything, only the kill", "feed, or a clean picture",
     f'<g {LINE}><rect x="8" y="10" width="20" height="16" rx="3.5"/><path d="M20 14.5h4M12 21.5h6"/></g>'),
    ("jobs", "Job files", "Render many clips", "with one command",
     f'<path d="M9 12l2 2 3.5-4M9 23l2 2 3.5-4M19 12.5h8M19 23.5h8" {LINE}/>'),
    ("hlae", "HLAE commands", "What already works, and", "what is still to come",
     f'<path d="M10 12l6 6-6 6M19 25h8" {LINE}/>'),
]
BUTTONS = [("website", "Open the website", 188, True), ("install", "Install", 108, False), ("commands", "Commands", 130, False)]
THEMES = {
    "light": dict(base="#e9eff8", blue="#6f9df0", sky="#a9c6f7", amber="#ffb52e", gold="#ffd977", veil="#fff", veil_top=.84, veil_end=.56,
                  title="#141c28", text="#3b475a", rim=1, line="#26406b", line_opacity=.2, shadow="#20385f", shadow_opacity=.2),
    "dark": dict(base="#121b2a", blue="#2f63c4", sky="#27477e", amber="#c97a0a", gold="#8a5a12", veil="#0d1420", veil_top=.5, veil_end=.72,
                 title="#fff", text="#c9d3e2", rim=.62, line="#9dbdf5", line_opacity=.22, shadow="#000", shadow_opacity=.45),
}


def glass(c, w, h, r, scene, content, label, pad=6):
    """A pane over `scene`: blurred in the middle, bent and brighter at the edge, with light on the rim."""
    x, y, pw, ph = pad, pad - 2, w - 2 * pad, h - 2 * pad
    rect = f'x="{x}" y="{y}" width="{pw}" height="{ph}" rx="{r}"'
    edge = min(11, h / 6)
    return f'''<svg xmlns="http://www.w3.org/2000/svg" width="{w}" height="{h}" viewBox="0 0 {w} {h}" role="img" aria-label="{label}">
  <defs>
    <clipPath id="pane"><rect {rect}/></clipPath>
    <filter id="soft" x="-50%" y="-50%" width="200%" height="200%"><feGaussianBlur stdDeviation="{min(56, h / 3):.1f}"/></filter>
    <filter id="blur"><feGaussianBlur stdDeviation="{edge / 4:.1f}"/></filter>
    <filter id="shadow" x="-20%" y="-20%" width="140%" height="150%"><feGaussianBlur stdDeviation="2.6"/></filter>
    <mask id="edge"><rect {rect} fill="none" stroke="#fff" stroke-width="{edge:.1f}" filter="url(#blur)"/></mask>
    <linearGradient id="veil" x1="0" y1="0" x2=".5" y2="1"><stop stop-color="{c['veil']}" stop-opacity="{c['veil_top']}"/><stop offset="1" stop-color="{c['veil']}" stop-opacity="{c['veil_end']}"/></linearGradient>
    <linearGradient id="rim" x1="0" y1="0" x2="1" y2="1"><stop stop-color="#fff" stop-opacity="{c['rim']}"/><stop offset=".32" stop-color="#fff" stop-opacity="{c['rim'] * .18:.2f}"/><stop offset=".68" stop-color="#fff" stop-opacity="{c['rim'] * .12:.2f}"/><stop offset="1" stop-color="#fff" stop-opacity="{c['rim'] * .85:.2f}"/></linearGradient>
    <linearGradient id="drop" x1="0" y1="0" x2="1" y2="1"><stop stop-color="#ffe08a"/><stop offset=".5" stop-color="#f7ab2b"/><stop offset="1" stop-color="#e0820f"/></linearGradient>
    <g id="scene">{scene}</g>
  </defs>
  <rect {rect} transform="translate(0 3)" fill="{c['shadow']}" fill-opacity="{c['shadow_opacity']}" filter="url(#shadow)"/>
  <g clip-path="url(#pane)">
    <use href="#scene"/>
    <rect {rect} fill="url(#veil)"/>
    <g mask="url(#edge)"><use href="#scene" transform="translate({w} {h}) scale(-1)"/><rect width="{w}" height="{h}" fill="#fff" fill-opacity="{c['rim'] * .16:.2f}"/></g>
    <rect {rect} fill="none" stroke="url(#rim)" stroke-width="5" filter="url(#blur)" opacity=".7"/>
  </g>
  <rect {rect} fill="none" stroke="{c['line']}" stroke-opacity="{c['line_opacity']}"/>
  <rect x="{x + 1}" y="{y + 1}" width="{pw - 2}" height="{ph - 2}" rx="{r - 1}" fill="none" stroke="url(#rim)" stroke-width="1.5"/>
{content}
</svg>
'''


def card(c, i, title, a, b, icon):
    # All cards look at one picture, so that its colors run on from pane to pane.
    left, top = i % 3 * 274, i // 3 * 172
    spots = [("amber", 60, 20, 150), ("blue", 400, 40, 170), ("gold", 760, 60, 150), ("sky", 120, 330, 170), ("amber", 480, 320, 130), ("blue", 800, 330, 170)]
    scene = f'<rect width="270" height="168" fill="{c["base"]}"/><g filter="url(#soft)" transform="translate({-left} {-top})">' + "".join(
        f'<circle cx="{x}" cy="{y}" r="{r}" fill="{c[color]}"/>' for color, x, y, r in spots) + "</g>"
    content = f'''  <g transform="translate(24 22)">
    <rect width="38" height="38" rx="11" fill="url(#drop)"/><rect x=".8" y=".8" width="36.4" height="36.4" rx="10.2" fill="none" stroke="url(#rim)" stroke-width="1.6"/>
    <g transform="translate(1 1)">{icon}</g>
  </g>
  <g {FONT}><text x="24" y="92" fill="{c['title']}" font-size="18" font-weight="650">{title}</text><text fill="{c['text']}" font-size="14.5"><tspan x="24" y="116">{a}</tspan><tspan x="24" y="136">{b}</tspan></text></g>'''
    return glass(c, 270, 168, 24, scene, content, f"{title}: {a} {b}")


def button(c, text, w, main):
    if main:
        c = {**c, "veil": "#ffc34a", "veil_top": .35, "veil_end": .2, "title": "#141c28", "rim": 1}
        scene = f'<rect width="{w}" height="56" fill="#f5a623"/><g filter="url(#soft)"><circle cx="20" cy="0" r="50" fill="#ffe08a"/><circle cx="{w}" cy="60" r="46" fill="#dd7d0c"/></g>'
    else:
        scene = f'<rect width="{w}" height="56" fill="{c["base"]}"/><g filter="url(#soft)"><circle cx="10" cy="50" r="38" fill="{c["blue"]}"/><circle cx="{w - 8}" cy="4" r="30" fill="{c["amber"]}"/></g>'
    content = f'  <text x="{w / 2:g}" y="31.5" text-anchor="middle" fill="{c["title"]}" font-size="16" font-weight="600" {FONT}>{text}</text>'
    return glass(c, w, 56, 22, scene, content, text)


for theme, colors in THEMES.items():
    for i, (name, *texts) in enumerate(CARDS):
        (HERE / f"card-{name}-{theme}.svg").write_text(card(colors, i, *texts))
    for name, *rest in BUTTONS:
        (HERE / f"button-{name}-{theme}.svg").write_text(button(colors, *rest))
