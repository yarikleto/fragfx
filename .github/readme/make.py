"""Draws the glass buttons and cards of README.md, for GitHub's light and dark theme. Run it after changing a text."""
from pathlib import Path

HERE = Path(__file__).parent
FONT = "font-family=\"-apple-system,BlinkMacSystemFont,'Segoe UI',Helvetica,Arial,sans-serif\""
LINE = 'fill="none" stroke="COLOR" stroke-width="1.9" stroke-linecap="round" stroke-linejoin="round"'
CARDS = [  # name, title, two lines of text, icon in a box of 36 x 36
    ("record", "Recording", "Every frame, with sound,", "in H.264 or ProRes",
     f'<circle cx="18" cy="18" r="9.5" {LINE}/><circle cx="18" cy="18" r="4.5" fill="COLOR"/>'),
    ("camera", "Free camera", "Fly through a demo,", "playing or paused",
     f'<path d="M18 8v20M8 18h20M15 11l3-3 3 3M15 25l3 3 3-3M11 15l-3 3 3 3M25 15l3 3-3 3" {LINE}/>'),
    ("path", "Camera paths", "Smooth flights through", "the points you save",
     f'<path d="M9 26C17 26 14 11 26 11" {LINE}/><g fill="COLOR"><circle cx="9.5" cy="26" r="3.2"/><circle cx="26.5" cy="11" r="3.2"/></g>'),
    ("hud", "HUD control", "Everything, only the kill", "feed, or a clean picture",
     f'<g {LINE}><rect x="8" y="10" width="20" height="16" rx="3.5"/><path d="M20 14.5h4M12 21.5h6"/></g>'),
    ("jobs", "Job files", "Render many clips", "with one command",
     f'<path d="M9 12l2 2 3.5-4M9 23l2 2 3.5-4M19 12.5h8M19 23.5h8" {LINE}/>'),
    ("hlae", "HLAE commands", "What already works, and", "what is still to come",
     f'<path d="M10 12l6 6-6 6M19 25h8" {LINE}/>'),
]
BUTTONS = [("website", "Open the website", 164, True), ("install", "Install", 92, False), ("commands", "Commands", 118, False)]
THEMES = {
    "light": dict(top="#fbfcfd", end="#e8ecf1", glow="#fff", glow_opacity=1, title="#10161f", text="#526071", icon="#b06c08",
                  rim="#fff", rim_opacity=1, line="#1b2a40", line_opacity=.17, shadow_opacity=.13),
    "dark": dict(top="#202834", end="#121820", glow="#8fa6c6", glow_opacity=.2, title="#f2f5f9", text="#98a5b6", icon="#f0a93a",
                 rim="#dbe7f8", rim_opacity=.42, line="#a9bdd8", line_opacity=.16, shadow_opacity=.5),
}


def glass(c, w, h, r, content, label):
    """A quiet pane: light falls on it from the top left, and a thin rim catches it."""
    x, y, pw, ph = 4.5, 2.5, w - 9, h - 9
    rect = f'x="{x}" y="{y}" width="{pw}" height="{ph}" rx="{r}"'
    return f'''<svg xmlns="http://www.w3.org/2000/svg" width="{w}" height="{h}" viewBox="0 0 {w} {h}" role="img" aria-label="{label}">
  <defs>
    <filter id="shadow" x="-10%" y="-20%" width="120%" height="150%"><feGaussianBlur stdDeviation="1.8"/></filter>
    <linearGradient id="pane" x1="0" y1="0" x2="0" y2="1"><stop stop-color="{c['top']}"/><stop offset="1" stop-color="{c['end']}"/></linearGradient>
    <radialGradient id="glow" cx=".12" cy="0" r=".85"><stop stop-color="{c['glow']}" stop-opacity="{c['glow_opacity']}"/><stop offset="1" stop-color="{c['glow']}" stop-opacity="0"/></radialGradient>
    <linearGradient id="rim" x1="0" y1="0" x2="1" y2="1"><stop stop-color="{c['rim']}" stop-opacity="{c['rim_opacity']}"/><stop offset=".45" stop-color="{c['rim']}" stop-opacity="{c['rim_opacity'] * .15:.2f}"/><stop offset="1" stop-color="{c['rim']}" stop-opacity="{c['rim_opacity'] * .4:.2f}"/></linearGradient>
  </defs>
  <rect {rect} transform="translate(0 2)" fill="#0a1220" fill-opacity="{c['shadow_opacity']}" filter="url(#shadow)"/>
  <rect {rect} fill="url(#pane)"/>
  <rect {rect} fill="url(#glow)"/>
  <rect {rect} fill="none" stroke="{c['line']}" stroke-opacity="{c['line_opacity']}"/>
  <rect x="{x + 1}" y="{y + 1}" width="{pw - 2}" height="{ph - 2}" rx="{r - 1}" fill="none" stroke="url(#rim)"/>
{content}
</svg>
'''


def card(c, title, a, b, icon):
    content = f'''  <g transform="translate(17 15)">{icon.replace("COLOR", c["icon"])}</g>
  <g {FONT}><text x="25" y="80" fill="{c['title']}" font-size="16.5" font-weight="600">{title}</text><text fill="{c['text']}" font-size="14"><tspan x="25" y="104">{a}</tspan><tspan x="25" y="124">{b}</tspan></text></g>'''
    return glass(c, 270, 150, 12, content, f"{title}: {a} {b}")


def button(c, text, w, main):
    if main:
        c = {**c, "top": "#f3b144", "end": "#e39a26", "glow_opacity": 0, "title": "#141c28", "rim": "#fff", "rim_opacity": .55, "line": "#7a4a05", "line_opacity": .35}
    content = f'  <text x="{w / 2:g}" y="28" text-anchor="middle" fill="{c["title"]}" font-size="15" font-weight="600" {FONT}>{text}</text>'
    return glass(c, w, 50, 10, content, text)


for theme, colors in THEMES.items():
    for name, *texts in CARDS:
        (HERE / f"card-{name}-{theme}.svg").write_text(card(colors, *texts))
    for name, *rest in BUTTONS:
        (HERE / f"button-{name}-{theme}.svg").write_text(button(colors, *rest))
