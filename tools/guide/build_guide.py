#!/usr/bin/env python3
"""build_guide.py - the Zeliard field guide: one self-contained HTML page made from the
player's own game files (see README.md in this folder).

    python3 build_guide.py [--game DIR] [--out DIR] [--work DIR] [--keep-work]

1. runs ./legend_dump (the port's legend model, mapview and sprite decoders, built by
   `make` here) into a scratch folder: legend.json + the decoded pictures;
2. runs the port's own headless binary (port/zeliard --screenshot) for the town streets,
   the shop interiors and the boss rooms;
3. crops and re-encodes every picture (PIL, palette PNGs at native size), and writes
   OUT/zeliard-guide.html with every picture inside it as a data: URI.

Everything this produces is derived from the game's copyrighted data.  The output folder
must be outside the repository (it refuses one inside), and nothing it writes is ever
committed, pushed or published with the project.
"""
import argparse
import base64
import hashlib
import html
import io
import json
import math
import os
import re
import shutil
import subprocess
import sys
import tempfile

try:
    from PIL import Image
except ImportError:                      # pragma: no cover
    sys.exit("build_guide.py needs Pillow (pip install pillow / apt install python3-pil)")

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
PORT = os.path.join(ROOT, "port")
KEY = (255, 0, 255)                      # legend_dump's "transparent"
PF = (48, 14, 272, 158)                  # the playfield on the 320x200 screen

SHOP_KIND = ["King", "Princess", "Sage", "Weapons", "Potions", "Church", "Bank", "Inn"]


def esc(s):
    return html.escape(str(s), quote=True)


# ------------------------------------------------------------------ the legend's text
CODE_PAREN = re.compile(r"\s*\((?=[^()]*(?:\b[0-9A-F]{3,4}\b|\.c\b|pro\b|eai\d|\[|shop\.c))[^()]*\)")


def plain(s):
    """the legend's sentences without the code references (addresses, file names)"""
    s = CODE_PAREN.sub("", s)
    s = re.sub(r"\s+([.,;:])", r"\1", s)
    return re.sub(r"\s{2,}", " ", s).strip()


def parse_page(lines):
    """legend lines -> (intro paragraphs, entries).  An entry = {title, value, rows, paras,
    subs}; a ROW with no value followed by text is a sub-entry (key items, enemies)."""
    intro, entries, cur, sub, para = [], [], None, None, []

    def flush():
        nonlocal para
        if para:
            text = " ".join(para)
            if sub is not None:
                sub["paras"].append(text)
            elif cur is not None:
                cur["paras"].append(text)
            else:
                intro.append(text)
        para = []

    for kind, label, value in lines:
        if kind == 2:
            flush()
            cur = {"title": label, "value": value, "rows": [], "paras": [], "subs": []}
            sub = None
            entries.append(cur)
        elif kind == 1:
            flush()
            if cur is not None and not value and not label.startswith(" ") and label not in ("Price", "Weapon shop", "Potion shop"):
                sub = {"name": label, "paras": []}
                cur["subs"].append(sub)
            elif cur is not None:
                cur["rows"].append((label.strip(), value))
        else:
            if label == "":
                flush()
                if cur is not None and not cur["subs"]:
                    cur = None                   # a blank line ends an entry; what follows is loose text
                    sub = None
                    entries.append({"loose": True, "paras": []})
                    cur = entries[-1]
                    cur.update(title="", value="", rows=[], subs=[])
                continue
            para.append(label)
    flush()
    return intro, entries


# ------------------------------------------------------------------------ pictures
def load_png(path, key=True):
    im = Image.open(path).convert("RGB")
    if not key:
        return im
    rgba = im.convert("RGBA")
    px = rgba.load()
    w, h = rgba.size
    for y in range(h):
        for x in range(w):
            r, g, b, _ = px[x, y]
            if (r, g, b) == KEY:
                px[x, y] = (0, 0, 0, 0)
    return rgba


def to_png_bytes(im):
    """an exact palette PNG (the game has at most 64 colours, so nothing is lost)"""
    rgba = im.convert("RGBA")
    colours = rgba.getcolors(257)
    if colours is None:
        buf = io.BytesIO()
        rgba.save(buf, "PNG", optimize=True)
        return buf.getvalue()
    pal, index = [], {}
    trans = None
    for _, c in sorted(colours, key=lambda t: -t[0]):
        if c[3] == 0:
            c = (0, 0, 0, 0)
            if c in index:
                continue
            trans = len(pal)
        index[c] = len(pal)
        pal.append(c)
    p = Image.new("P", rgba.size)
    data = [index[c if c[3] else (0, 0, 0, 0)] for c in rgba.getdata()]
    p.putdata(data)
    flat = []
    for c in pal:
        flat += list(c[:3])
    p.putpalette(flat + [0] * (768 - len(flat)))
    buf = io.BytesIO()
    if trans is not None:
        p.save(buf, "PNG", optimize=True, transparency=trans)
    else:
        p.save(buf, "PNG", optimize=True)
    return buf.getvalue()


def uri(im):
    return "data:image/png;base64," + base64.b64encode(to_png_bytes(im)).decode("ascii")


class Pics:
    """every picture used more than once becomes one CSS class (defined once)"""

    def __init__(self):
        self.css = {}        # class -> rule
        self.size = {}

    def cls(self, im):
        b = to_png_bytes(im)
        h = "p" + hashlib.sha1(b).hexdigest()[:10]
        if h not in self.css:
            self.css[h] = ".%s{background-image:url(data:image/png;base64,%s)}" % (h, base64.b64encode(b).decode("ascii"))
            self.size[h] = im.size
        return h

    def span(self, im, scale=2, label="", extra=""):
        if im is None:
            return ""
        c = self.cls(im)
        w, h = im.size
        lab = ' role="img" aria-label="%s"' % esc(label) if label else ' aria-hidden="true"'
        return '<i class="px %s %s" style="width:%dpx;height:%dpx"%s></i>' % (c, extra, w * scale, h * scale, lab)

    def stylesheet(self):
        return "\n".join(self.css.values())


# --------------------------------------------------------------------- the captures
class Shooter:
    def __init__(self, game, work, binary):
        self.game, self.work, self.bin = game, work, binary
        self.n = 0

    def shot(self, args, frame):
        self.n += 1
        path = os.path.join(self.work, "shot%03d.png" % self.n)
        cmd = [self.bin, "--dir", self.game, "--no-music"] + args + ["--screenshot", str(frame), path]
        try:
            subprocess.run(cmd, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=120, check=False)
        except subprocess.TimeoutExpired:
            return None
        return Image.open(path).convert("RGB") if os.path.exists(path) else None


def playfield(im):
    return im.crop(PF) if im else None


def most_action(frames):
    """the frame that differs most from the room's still background (the per-pixel most
    common colour over all the frames): the one where most of the boss is on screen"""
    if len(frames) < 3:
        return frames[-1]
    data = [list(f.getdata()) for f in frames]
    bg = []
    for px in zip(*data):
        cnt = {}
        for c in px:
            cnt[c] = cnt.get(c, 0) + 1
        bg.append(max(cnt, key=cnt.get))
    score = [sum(1 for a, b in zip(d, bg) if a != b) for d in data]
    n = len(bg)
    # a frame that differs almost everywhere is the view scrolled away, not the boss
    ok = [s if s < n * 0.45 else -1 for s in score]
    return frames[ok.index(max(ok))]


# -------------------------------------------------------------------- the content
def town_short(label):
    return label.split(" ")[0] if " " in label else label


def money(n):
    return "{:,}".format(n)


def build(args):
    work = args.work or tempfile.mkdtemp(prefix="zelguide-")
    os.makedirs(work, exist_ok=True)
    dump = os.path.join(HERE, "legend_dump")
    if not os.path.exists(dump):
        sys.exit("build the exporter first: make -C %s" % HERE)
    subprocess.run([dump, args.game, work], check=True)
    D = json.load(open(os.path.join(work, "legend.json")))
    img = lambda n, key=True: load_png(os.path.join(work, "img", n + ".png"), key) if os.path.exists(os.path.join(work, "img", n + ".png")) else None
    P = Pics()
    zel = os.path.join(PORT, "zeliard")
    S = Shooter(args.game, work, zel) if os.path.exists(zel) else None
    if not S:
        print("note: %s not built; towns, shops and bosses go without screenshots" % zel, file=sys.stderr)

    pages = {p["title"]: parse_page(p["lines"]) for p in D["pages"]}
    towns = D["towns"]
    maps = D["maps"]
    arms = D["arms"]
    drugs = D["drugs"]
    spells = D["spell_name"]
    std = D["stdply"]
    tlab = {t["index"]: t["label"] for t in towns}
    byid = {}
    for t in towns:
        byid.setdefault(t["id"], []).append(t)

    def stock(t, armour, i):
        tid = t["id"]
        if tid < 1 or tid > 9:
            return False
        if armour:
            if not (t["shops"] & 8):
                return False
            base, bit = (0xD2, i) if i < 6 else (0xDB, i - 6)
        else:
            if not (t["shops"] & 16):
                return False
            base, bit = 0xC9, i
        return bool(std[base + tid - 1] & (0x80 >> bit))

    def prices(armour, i):
        out = []
        for t in towns:
            if stock(t, armour, i):
                tbl = arms if armour else drugs
                out.append((t, tbl[i]["price"][t["id"] - 1]))
        return out

    def price_list(armour, i):
        ps = prices(armour, i)
        if not ps:
            return '<p class="muted">Not sold in any shop.</p>'
        lo = min(p for _, p in ps)
        cells = "".join('<li%s><a href="#town-%d">%s</a><b>%s G</b></li>' % (' class="best"' if p == lo and len(ps) > 1 else "", t["index"], esc(town_short(t["label"])), money(p)) for t, p in ps)
        return '<ul class="prices">%s</ul>' % cells

    def search_attr(*parts):
        return esc(" ".join(str(p) for p in parts if p).lower())

    # ---------------------------------------------------------------- screenshots
    town_pic, shop_pic, boss_pic, stone = {}, {}, {}, None
    if S:
        for t in towns:
            doors = [d for d in t.get("doors", []) if d["dest"] < 8]
            col = t.get("start_col") or (doors[0]["col"] if doors else 20)
            im = S.shot(["--town", str(t["index"]), "--town-col", str(col)], 5)
            if im:
                town_pic[t["index"]] = playfield(im)
                if stone is None:
                    stone = im.crop((0, 0, 48, 200))
            for d in doors:
                im = S.shot(["--town", str(t["index"]), "--town-col", str(d["col"]), "--script", "U2 .30"], 25)
                if im:
                    shop_pic[(t["index"], d["dest"])] = playfield(im)
        for b in D["bosses"]:
            if b["map"] < 0:
                continue
            shots = [S.shot(["--map", str(b["map"]), "--life", "255"], fr) for fr in range(25, 400, 15)]
            shots = [x for x in shots if x is not None]
            # keep the fight: the HUD's ENEMY row stays as it is in the first shot until the
            # hero falls (then the sage's screen comes up with GOLD there instead)
            hud = lambda im: list(im.crop((50, 171, 80, 180)).getdata()) + list(im.crop((50, 184, 100, 194)).getdata())
            frames = [playfield(x) for x in shots if hud(x) == hud(shots[0])] if shots else []
            if frames:
                boss_pic[b["ai"]] = most_action(frames)

    def shot_img(im, alt, cls="shot"):
        if im is None:
            return ""
        return '<img class="px %s" src="%s" width="%d" height="%d" alt="%s" loading="lazy">' % (cls, uri(im), im.size[0], im.size[1], esc(alt))

    # ------------------------------------------------------------------ sections
    sec = []

    # ---- items
    it_intro, it_entries = pages["Items"]
    effects = {e["title"]: e for e in it_entries if not e.get("loose")}
    keyent = effects.get("Key items", {"subs": [], "paras": []})
    potion_cards = []
    for i, dr in enumerate(drugs):
        e = effects.get(dr["name"], {"paras": []})
        eff = plain(e["paras"][0]) if e["paras"] else ""
        quote = dr["desc"]
        potion_cards.append(
            '<article class="card" id="item-%d" data-search="%s"><header>%s<h3>%s</h3></header>'
            '<p class="effect">%s</p>%s%s</article>' % (
                i, search_attr(dr["name"], eff, "potion item"), P.span(img("potion%d" % i), 2, dr["name"]), esc(dr["name"]), esc(eff),
                price_list(False, i), '<blockquote>%s</blockquote>' % esc(quote) if quote else ""))
    # key items and where the caverns hold them
    found = {}
    for m in maps:
        for it in m.get("items", []):
            lab = it["label"]
            found.setdefault(lab.replace("ROCK ", ""), []).append((m, lab.startswith("ROCK ")))
    KEYPIC = {"Key": "key0", "Lion's head Key": "key1"}
    KEYFIND = {"Key": "KEY", "Lion's head Key": "LION KEY", "Hero's Crest": "HERO CREST", "Glory Crest": "GLORY CREST"}
    worn = D["worn_name"]
    for k, w in enumerate(worn):
        KEYPIC[w] = "worn%d" % k
        KEYFIND[w] = w.split(" ")[0].upper() + " SHOES" if "shoes" in w else w.upper()
    KEYPIC[D["msg_glory_crest"]] = "crest1"
    KEYPIC[D["msg_hero_crest"]] = "crest2"
    key_cards = []
    wear_note = []
    for sub in keyent["subs"]:
        name = sub["name"]
        what = plain(" ".join(sub["paras"]))
        if "Wear the shoes" in what:
            what, tail = what.split("Wear the shoes", 1)
            wear_note.append("Wear the shoes" + tail)
            what = what.strip()
        where = found.get(KEYFIND.get(name, name.upper()), [])
        if name == "Key":
            wtxt = "Lying in the caverns, in chests, and left behind by most bosses (%d placed in the maps)." % len(where)
        elif where:
            wtxt = "Found in " + ", ".join('<a href="#map-%d">%s</a>%s' % (m["index"], esc(m["place"] or m["name"]), " (inside a rock)" if rk else "") for m, rk in where) + "."
        else:
            wtxt = '<span class="unsure">Not in any cavern map\'s item records; it is handed over somewhere else (where is not decoded here).</span>'
        key_cards.append('<article class="card" data-search="%s"><header>%s<h3>%s</h3></header><p class="effect">%s</p><p class="where">%s</p></article>' % (
            search_attr(name, what, "key item"), P.span(img(KEYPIC.get(name, "")) if KEYPIC.get(name) else None, 2, name), esc(name), esc(what), wtxt))
    sec.append(("items", "Items", P.span(img("potion0"), 1),
                "".join("<p>%s</p>" % esc(plain(p)) for p in it_intro) +
                '<h3 class="sub">Potions and charms</h3><div class="grid">%s</div>' % "".join(potion_cards) +
                '<h3 class="sub">Key items</h3><p>%s</p><div class="grid">%s</div>' % (esc(" ".join([plain(" ".join(keyent["paras"]))] + wear_note)), "".join(key_cards))))

    # ---- weapons and shields
    lvl_cols = [0, 2, 4, 8, 12, 16]
    arm_cards = []
    sd = D["sword_damage"]
    a_intro, a_entries = pages["Weapons & shields"]
    a_by = {e["title"]: e for e in a_entries if not e.get("loose")}
    for i in range(6):
        a = arms[i]
        note = ""
        e = a_by.get(a["name"])
        if e:
            extra = [plain(p) for p in e["paras"] if not p.startswith('"')]
            note = "".join('<p class="note">%s</p>' % esc(x) for x in extra)
        dmg = "".join("<td>%d</td>" % sd[i][l] for l in lvl_cols)
        where = ""
        if i == 5:
            fw = found.get("ENCHANT SWORD", [])
            where = '<p class="where">In a treasure box: %s.</p>' % ", ".join('<a href="#map-%d">%s</a>' % (m["index"], esc(m["place"])) for m, _ in fw) if fw else ""
        arm_cards.append(
            '<article class="card" id="arm-%d" data-search="%s"><header>%s<h3>%s</h3></header>'
            '<dl class="stats"><div><dt>Attack</dt><dd>%d + level/2</dd></div></dl>'
            '<div class="tw"><table class="mini"><tr><th>Level</th>%s</tr><tr><th>A hit</th>%s</tr></table></div>%s%s%s%s</article>' % (
                i, search_attr(a["name"], "sword weapon"), P.span(img("sword%d" % i), 2, a["name"]), esc(a["name"]), D["sword_base"][i],
                "".join("<td>%d</td>" % l for l in lvl_cols), dmg,
                price_list(True, i) if i < 5 else "", where, note,
                '<blockquote>%s</blockquote>' % esc(a["desc"]) if a["desc"] and i < 5 else ""))
    shield_notes = []
    for e in a_entries:
        if e.get("loose"):
            shield_notes += [plain(p) for p in e["paras"] if "shield" in p.lower()]
    sh_cards = []
    for i in range(6):
        a = arms[6 + i]
        div = 2 << ((i + 2) // 2)
        sh_cards.append(
            '<article class="card" id="arm-%d" data-search="%s"><header>%s<h3>%s</h3></header>'
            '<dl class="stats"><div><dt>Durability</dt><dd>%d</dd></div><div><dt>Touch damage</dt><dd>1/%d</dd></div><div><dt>Holy Water</dt><dd>+%d</dd></div></dl>%s%s</article>' % (
                6 + i, search_attr(a["name"], "shield"), P.span(img("shield%d" % i), 2, a["name"]), esc(a["name"]),
                D["shield_dur"][i], div, D["holy_water"][i], price_list(True, 6 + i),
                '<blockquote>%s</blockquote>' % esc(a["desc"]) if a["desc"] else ""))
    sec.append(("arms", "Weapons & shields", P.span(img("sword2"), 1),
                "<p>Bought at the weapon shops; buying trades in the one you carry for half of that town's price for it. "
                "A sword hit does the sword's base plus half your level (the table: damage a hit by level, without Sabre Oil).</p>"
                '<h3 class="sub">Swords</h3><div class="grid">%s</div>' % "".join(arm_cards) +
                '<h3 class="sub">Shields</h3>%s<div class="grid">%s</div>' % ("".join("<p>%s</p>" % esc(n) for n in shield_notes), "".join(sh_cards))))

    # ---- spells and levels
    s_intro, s_entries = pages["Spells"]
    s_by = {e["title"]: e for e in s_entries if not e.get("loose")}
    lm = D["level_magic"]
    sp_cards = []
    for i, nm in enumerate(spells):
        tid = i + 2
        tw = [t for t in towns if t["id"] == tid and t["shops"] & 4]
        sage = D["sage_name"][i + 1] if i + 1 < 8 else ""
        e = s_by.get(nm, {"paras": []})
        notes = "".join('<p class="note">%s</p>' % esc(plain(p)) for p in e["paras"])
        sp_cards.append(
            '<article class="card" id="spell-%d" data-search="%s"><header>%s<h3>%s</h3></header>'
            '<dl class="stats"><div><dt>Damage a hit</dt><dd>%d</dd></div><div><dt>Charges at start</dt><dd>%d</dd></div>'
            '<div><dt>at level 8</dt><dd>%d</dd></div><div><dt>at level 16</dt><dd>%d</dd></div></dl>'
            '<p class="where">Taught by <b>%s</b>%s, the first time you meet him.</p>%s</article>' % (
                i, search_attr(nm, sage, "spell magic", *(t["label"] for t in tw)), P.span(img("magic%d" % i), 2, nm), esc(nm),
                D["magic_base"][i], std[0xB4 + i], lm[7][i], lm[15][i], esc(sage),
                (' in <a href="#town-%d">%s</a>' % (tw[0]["index"], esc(tw[0]["label"]))) if tw else "", notes))
    rows = ['<tr><td>0</td><td>start</td><td>%d</td>%s</tr>' % (std[0xB2] | std[0xB3] << 8, "".join("<td>%d</td>" % std[0xB4 + k] for k in range(7)))]
    for L in range(1, 17):
        rows.append('<tr><td>%d</td><td>%s</td><td>%d</td>%s</tr>' % (L, money(D["exp_next"][L - 1]), D["level_hp"][L - 1], "".join("<td>%d</td>" % lm[L - 1][k] for k in range(7))))
    caps = []
    for t in towns:
        if t["shops"] & 4 and 1 <= t["id"] <= 8:
            c = D["sage_cap"][t["id"] - 1]
            caps.append('<li><a href="#town-%d">%s</a> <b>%s</b> up to %s</li>' % (t["index"], esc(t["label"]), esc(D["sage_name"][t["id"] - 1]), "any level" if c == 255 else "level %d" % c))
    sec.append(("spells", "Spells & levels", P.span(img("magic0"), 1),
                "".join("<p>%s</p>" % esc(plain(p)) for p in s_intro if "not decoded" not in p) +
                '<div class="grid">%s</div>' % "".join(sp_cards) +
                '<h3 class="sub" id="levels">Levels</h3><p>A sage raises your level when you have the EXP for it, up to his own limit. '
                'Each level sets your maximum HP and the charges of every spell (learned or not).</p>'
                '<ul class="caps">%s</ul>' % "".join(caps) +
                '<div class="tw"><table class="wide"><thead><tr><th>Level</th><th>EXP to reach it</th><th>Max HP</th>%s</tr></thead><tbody>%s</tbody></table></div>' % (
                    "".join("<th>%s</th>" % esc(s) for s in spells), "".join(rows))))

    # ---- towns
    t_intro, t_entries = pages["Towns"]
    t_by = {e["title"]: e for e in t_entries if not e.get("loose")}
    town_cards = []
    shop_label = D["shop_label"]
    for t in towns:
        tid = t["id"]
        e = t_by.get(t["label"], {"rows": [], "paras": []})
        blocks = []
        kinds = [SHOP_KIND[s] for s in range(8) if t["shops"] & (1 << s)]
        if t["shops"] & 8 and 1 <= tid <= 9:
            li = "".join('<li>%s<a href="#arm-%d">%s</a><b>%s G</b></li>' % (P.span(img("sword%d" % i if i < 6 else "shield%d" % (i - 6)), 1), i, esc(arms[i]["name"]), money(arms[i]["price"][tid - 1])) for i in range(12) if stock(t, True, i))
            blocks.append('<div class="shop"><h4>%s</h4><ul class="stock">%s</ul></div>' % (esc(shop_label[3] or "Weapons"), li))
        if t["shops"] & 16 and 1 <= tid <= 9:
            li = "".join('<li>%s<a href="#item-%d">%s</a><b>%s G</b></li>' % (P.span(img("potion%d" % i), 1), i, esc(drugs[i]["name"]), money(drugs[i]["price"][tid - 1])) for i in range(8) if stock(t, False, i))
            blocks.append('<div class="shop"><h4>%s</h4><ul class="stock">%s</ul></div>' % (esc(shop_label[4] or "Potions"), li))
        facts = []
        if t["shops"] & 128 and 1 <= tid <= 9:
            facts.append("<div><dt>%s</dt><dd>%s G a night</dd></div>" % (esc(shop_label[7] or "Inn"), money(D["inn_price"][tid - 1])))
        if t["shops"] & 64 and 1 <= tid <= 9:
            bi, bo = D["bank_in"][tid - 1], D["bank_out"][tid - 1]
            facts.append("<div><dt>%s</dt><dd>%d alma%s &rarr; %d G</dd></div>" % (esc(shop_label[6] or "Bank"), bi, "" if bi == 1 else "s", bo))
        if t["shops"] & 32:
            facts.append("<div><dt>%s</dt><dd>free</dd></div>" % esc(shop_label[5] or "Church"))
        sage = ""
        if t["shops"] & 4 and 1 <= tid <= 8:
            c = D["sage_cap"][tid - 1]
            teach = spells[tid - 2] if 2 <= tid <= 8 else None
            sage = '<p class="sage"><b>%s</b>: raises you up to %s; %s.</p>' % (
                esc(D["sage_name"][tid - 1]), "any level" if c == 255 else "level %d" % c,
                'teaches <a href="#spell-%d">%s</a>' % (tid - 2, esc(teach)) if teach else "teaches no spell")
        notes = [plain(p) for p in e["paras"][1:]]
        gallery = []
        for d in t.get("doors", []):
            if d["dest"] < 8 and (t["index"], d["dest"]) in shop_pic:
                lab = shop_label[d["dest"]] or (D["sage_name"][tid - 1] if d["dest"] == 2 and 1 <= tid <= 8 else SHOP_KIND[d["dest"]])
                gallery.append('<figure>%s<figcaption>%s</figcaption></figure>' % (shot_img(shop_pic[(t["index"], d["dest"])], lab, "shot sm"), esc(lab)))
        town_cards.append(
            '<article class="card town" id="town-%d" data-search="%s"><header><h3>%s</h3>%s</header>%s'
            '<p class="kinds">%s</p>%s<dl class="stats">%s</dl>%s<div class="shops">%s</div>%s</article>' % (
                t["index"], search_attr(t["label"], " ".join(kinds), D["sage_name"][tid - 1] if 1 <= tid <= 8 and t["shops"] & 4 else ""),
                esc(t["label"]), '<span class="tag">underground</span>' if t.get("underground") else "",
                shot_img(town_pic.get(t["index"]), t["label"]), esc(", ".join(kinds) or "No shops"), sage, "".join(facts),
                "".join('<p class="note">%s</p>' % esc(n) for n in notes if n),
                "".join(blocks), '<div class="gallery">%s</div>' % "".join(gallery) if gallery else ""))
    # the price matrix
    sell = [t for t in towns if t["shops"] & 24 and 1 <= t["id"] <= 9]
    mrows = []
    for armour, tbl, n in ((False, drugs, 8), (True, arms, 12)):
        for i in range(n):
            if armour and i == 5:
                continue
            cells = []
            ps = [p for _, p in prices(armour, i)]
            lo = min(ps) if ps else None
            for t in sell:
                if stock(t, armour, i):
                    p = tbl[i]["price"][t["id"] - 1]
                    cells.append('<td%s>%s</td>' % (' class="best"' if p == lo and len(ps) > 1 else "", money(p)))
                else:
                    cells.append('<td class="no">&middot;</td>')
            mrows.append('<tr><th>%s%s</th>%s</tr>' % (P.span(img(("sword%d" % i if i < 6 else "shield%d" % (i - 6)) if armour else "potion%d" % i), 1), esc(tbl[i]["name"]), "".join(cells)))
    sec.append(("towns", "Towns", P.span(img("key0"), 1),
                "<p>Every town's shops, from its own map; the stock is what each shop holds in a new game, and the pictures are the port drawing the street and each shop the moment you walk in.</p>"
                '<div class="grid towns">%s</div>' % "".join(town_cards) +
                '<h3 class="sub" id="prices">Price table</h3><p>Gold, new-game stock; the cheapest town is marked.</p>'
                '<div class="tw"><table class="wide matrix"><thead><tr><th></th>%s</tr></thead><tbody>%s</tbody></table></div>' % (
                    "".join('<th><a href="#town-%d">%s</a></th>' % (t["index"], esc(town_short(t["label"]))) for t in sell), "".join(mrows))))

    # ---- caverns
    pick = {p["state"]: p["img"] for c in D["caverns"] for p in c.get("pickups", [])}
    KIND_STATE = {0: 0x13, 1: 0x16, 2: 0x17, 3: 0x18, 4: 0x19, 5: 0x1A, 6: 0x1D, 7: 0x15, 8: 0x1C, 9: 0x10, 10: 0x11}
    KIND_NAME = {0: "chest", 1: "key", 2: "lion key", 3: "potion", 4: "full potion", 5: "shoes", 6: "crest", 7: "almas", 8: "message", 9: "rock", 10: "loose block"}
    boss_by_map = {b["map"]: b for b in D["bosses"]}
    home = boss_homes(maps, towns)
    cav_html = []
    hz = D["hazard"]
    e_intro, _ = pages["Enemies"]
    for cv in D["caverns"]:
        c = cv["cavern"]
        cmaps = [m for m in maps if m["cavern"] == c and not m["boss_room"]]
        if c == 8:
            cmaps += [m for m in maps if m["cavern"] > 8 and not m["boss_room"]]
        ecards = []
        for en in cv["enemies"]:
            hp = en["hp"]
            dtxt = "" if hp < 0 else drop_summary(en["drop_text"])
            pic = img(en["img"]) if en.get("img") else None
            ecards.append(
                '<article class="card enemy" data-search="%s"><header>%s<h4>%s<sup title="The game names none of its cavern enemies; this is the port\'s name">&dagger;</sup></h4></header>'
                '<dl class="stats"><div><dt>HP</dt><dd>%s</dd></div><div><dt>Touch</dt><dd>%d</dd></div><div><dt>EXP</dt><dd>%d</dd></div><div><dt>Placed</dt><dd>%d</dd></div></dl>'
                '%s%s</article>' % (
                    search_attr(en["name"], cv["place"], "enemy"), P.span(pic, 3, en["name"]), esc(en["name"]),
                    "cannot be hurt" if hp < 0 else hp, en["contact"], en["exp"], en["count"],
                    '<p class="drops"><span>Drops</span> %s</p>' % esc(dtxt) if dtxt else "",
                    '<p class="note">%s</p>' % esc(plain(en["rule"])) if en["rule"] else ""))
        mhtml = []
        for m in cmaps:
            mhtml.append(map_figure(m, P, img, pick, KIND_STATE, KIND_NAME, tlab))
        bosses_here = [b for b in D["bosses"] if home.get(b["map"]) == ("cavern", c)]
        cav_html.append(
            '<section class="cavern" id="cavern-%d" data-search="%s"><h3 class="sub">%s <span class="tag">cavern %d</span></h3>'
            '<p class="muted">Harmful floors here cost %d HP a frame.%s</p>'
            '<div class="grid enemies">%s</div>%s</section>' % (
                c, search_attr(cv["place"], *(m["place"] for m in cmaps)), esc(cv["place"]), c, hz[c - 1] if c - 1 < len(hz) else 0,
                (" Boss: " + ", ".join('<a href="#boss-%d">%s</a>' % (b["ai"], esc(b["name"])) for b in bosses_here) + ".") if bosses_here else "",
                "".join(ecards), "".join(mhtml)))
    other = [m for m in maps if m["cavern"] > 8 or (m["cavern"] <= 8 and m["boss_room"])]
    sec.append(("caverns", "Caverns", P.span(img("pickup13") if "pickup13" in pick.values() else None, 1),
                "".join("<p>%s</p>" % esc(plain(p)) for p in e_intro if not p.startswith("Harmful")) +
                "<p>Each map is drawn from the cavern's real tiles. Tap <b>Zoom</b> for the full-size map with its doors (cyan; the label names where a door leads, a red one is a boss door, a dashed one starts locked) and its items (gold). The maps wrap around left to right.</p>"
                + "".join(cav_html)))

    # ---- bosses
    b_intro, b_entries = pages["Bosses"]
    b_cards = []
    hit_data = {}
    src_names = [a["name"] for a in arms[:6]] + spells + ["Magia Stone orb"]
    for b in D["bosses"]:
        m = maps[b["map"]] if 0 <= b["map"] < len(maps) else None
        rule = plain(b["rule"])
        hits = b["hits"]
        hit_data[b["ai"]] = {"hp": b["hp"], "hits": hits}
        table = ""
        if any(h[0] >= 0 for h in hits[8]):
            table = '<div class="tw"><table class="dmg" data-ai="%d">%s</table></div>' % (b["ai"], dmg_table(hits[8], b["hp"], src_names))
        after = ", ".join(x.title() for x in b["after"])
        b_cards.append(
            '<article class="card boss" id="boss-%d" data-search="%s"><header><h3>%s</h3><span class="tag">%s</span></header>%s'
            '<dl class="stats">%s</dl><p class="rule">%s</p>%s%s</article>' % (
                b["ai"], search_attr(b["name"], m["place"] if m else "", "boss"), esc(b["name"]),
                esc(m["place"]) if m else "", shot_img(boss_pic.get(b["ai"]), b["name"]),
                "" if b["ai"] == 16 else '<div><dt>HP</dt><dd>%d</dd></div><div><dt>EXP</dt><dd>%d</dd></div><div><dt>Almas</dt><dd>%d</dd></div>' % (b["hp"], b["exp"], b["almas"]),
                esc(rule), table, '<p class="where">Left in the room once it falls: %s.</p>' % esc(after) if after else ""))
    sec.append(("bosses", "Bosses", "",
                "<p>HP, EXP and almas come from each boss's own data, the damage from the port's boss code. A boss can be hit at most every other frame. "
                "The tables give the damage of one hit and the hits it takes, without Sabre Oil, at the level you pick:</p>"
                '<p class="lvl"><label for="lvl">Your level <output id="lvlv">8</output></label><input type="range" id="lvl" min="0" max="16" value="8"></p>'
                '<div class="grid bosses">%s</div>' % "".join(b_cards)))

    # ---- route
    route = route_html(D, maps, towns, boss_by_map, found, home)
    sec.insert(0, ("route", "Route", "", route))

    # ---------------------------------------------------------------- the page
    page = render_page(sec, P, stone, town_pic.get(1) or town_pic.get(0), hit_data, src_names, D)
    out = os.path.join(args.out, "zeliard-guide.html")
    os.makedirs(args.out, exist_ok=True)
    with open(out, "w", encoding="utf-8") as f:
        f.write(page)
    if not args.keep_work and not args.work:
        shutil.rmtree(work, ignore_errors=True)
    print("%s  %.1f MB" % (out, os.path.getsize(out) / 1e6))


def drop_summary(drops):
    """the four equally likely drops as chances, e.g. 1/2 1 alma, 1/4 10 almas, 1/4 nothing"""
    if not drops:
        return ""
    names = []
    for d in drops:
        n = {"1": "1 alma", "10": "10 almas", "100": "100 almas"}.get(d, d)
        names.append(n)
    out = []
    for n in sorted(set(names), key=lambda x: (x == "nothing", names.index(x))):
        k = names.count(n)
        out.append("%s %s" % ({1: "1/4", 2: "1/2", 3: "3/4", 4: "always"}[k], n))
    return ", ".join(out)


def dmg_table(row, hp, names):
    weak = any(w != p for p, w in row if p >= 0)
    th = "<tr><th></th><th>A hit</th>%s<th>Hits</th></tr>" % ("<th>Weak point</th>" if weak else "")
    out = [th]
    for i, (p, w) in enumerate(row):
        if p < 0:
            continue
        k = ("%d" % math.ceil(hp / max(p, w))) if max(p, w) > 0 else "&ndash;"
        out.append("<tr><th>%s</th><td>%s</td>%s<td>%s</td></tr>" % (esc(names[i]), p if p > 0 else "none", ("<td>%d</td>" % w) if weak else "", k))
    return "".join(out)


def map_figure(m, P, img, pick, KIND_STATE, KIND_NAME, tlab):
    w = m.get("width", 0)
    if not w:
        return ""
    W, H = w * 8, 512
    im = img("map%02d" % m["index"], key=False)
    pins = []
    for d in m.get("doors", []):
        x, y = (d["col"] * 8 + 8) / W * 100, (d["row"] * 8 + 4) / H * 100
        cls = "door boss" if d["label"].startswith("BOSS") else "door"
        if d["locked"]:
            cls += " locked"
        lab = d["label"]
        pins.append('<span class="pin %s" style="left:%.2f%%;top:%.2f%%"><em>%s</em></span>' % (cls, x, y, esc(lab)))
    items = []
    for it in m.get("items", []):
        x, y = (it["col"] * 8 + 8) / W * 100, (it["row"] * 8 + 8) / H * 100
        lab = it["label"] or KIND_NAME.get(it["kind"], "")
        st = KIND_STATE.get(it["kind"])
        pic = P.span(img(pick[st]), 1) if st in pick else ""
        pins.append('<span class="pin item" style="left:%.2f%%;top:%.2f%%">%s<em>%s</em></span>' % (x, y, pic, esc(lab.title())))
        if it["label"]:
            items.append(it["label"].title())
    doors = [d["label"] for d in m.get("doors", [])]
    counts = {}
    for x in items:
        counts[x] = counts.get(x, 0) + 1
    it_txt = ", ".join("%s%s" % (k, " &times;%d" % v if v > 1 else "") for k, v in sorted(counts.items()))
    to_towns = sorted({d["label"] for d in m.get("doors", []) if d["dest_map"] & 0x80})
    return ('<figure class="map" id="map-%d" style="--w:%dpx;--h:%dpx;--ar:%d/%d"><figcaption><b>%s</b> <span class="muted">%s &middot; %d&times;64 cells</span>'
            '<button type="button" class="zoom" aria-expanded="false">Zoom</button></figcaption>'
            '<div class="mapscroll"><div class="mapinner"><img src="%s" alt="Map %s" width="%d" height="%d" loading="lazy">%s</div></div>'
            '<p class="maplist"><span>Doors</span> %s</p>%s</figure>') % (
        m["index"], W, H, W, H, esc(m["place"]), esc(m["name"]), w, uri(im) if im else "", esc(m["name"]), W, H, "".join(pins),
        esc(", ".join(doors)) or "none",
        '<p class="maplist"><span>Items</span> %s</p>' % it_txt if it_txt else "")


def boss_homes(maps, towns):
    """where each boss room is entered from: ("cavern", c) when a door of a cavern map leads into
    it, ("town", index) when a town's cave mouth does, ("after", map) for a room only another
    boss room leads to"""
    home = {}
    for m in maps:
        if m["boss_room"] or m["cavern"] > 8:
            continue
        for d in m.get("doors", []):
            t = d["dest_map"]
            if not t & 0x80 and 0 <= t < len(maps) and (maps[t]["boss_room"] or maps[t]["cavern"] > 8):
                home.setdefault(t, ("cavern", m["cavern"]))
    for t in towns:
        for cave in t.get("caves", []):
            mi = cave["map"]
            if 0 <= mi < len(maps) and maps[mi]["boss_room"]:
                home.setdefault(mi, ("town", t["index"]))
    for m in maps:
        if m["index"] not in home and (m["boss_room"] or m["cavern"] > 8):
            home[m["index"]] = ("after", m["index"] - 1)
    return home


def route_html(D, maps, towns, boss_by_map, found, home):
    """the order of the journey, read off the door records: which town opens onto which cavern,
    where each cavern's boss door is and which towns its maps lead out to"""
    cav_of = {m["index"]: m["cavern"] for m in maps}
    steps = []
    for cv in D["caverns"]:
        c = cv["cavern"]
        cm = [m for m in maps if m["cavern"] == c]
        entry = sorted({t["label"] for t in towns for cave in t.get("caves", []) if cav_of.get(cave["map"]) == c and not maps[cave["map"]]["boss_room"]})
        exits = sorted({D_town(towns, d["dest_map"] & 0x7F) for m in cm for d in m.get("doors", []) if d["dest_map"] & 0x80} - set(entry) - {None})
        bosses = [b for b in D["bosses"] if home.get(b["map"]) == ("cavern", c) and maps[b["map"]]["cavern"] <= 8]
        places = []
        for m in cm:
            if not m["boss_room"] and m["place"] not in places:
                places.append(m["place"])
        keyitems = []
        for m in cm:
            for it in m.get("items", []):
                l = it["label"].replace("ROCK ", "")
                if any(w in l for w in ("SHOES", "CREST", "LION", "ENCHANT")):
                    keyitems.append('%s (<a href="#map-%d">%s</a>)' % (esc(l.title()), m["index"], esc(m["place"])))
        nxt = []
        for m in cm:
            for d in m.get("doors", []):
                if not d["dest_map"] & 0x80 and 0 <= d["dest_map"] < len(maps):
                    dc = cav_of.get(d["dest_map"])
                    if dc and dc != c and dc not in nxt:
                        nxt.append(dc)
        li = ['<b>%s</b>' % esc(" / ".join(places) or cv["place"])]
        if entry:
            li.append("reached from %s" % ", ".join('<a href="#town-%d">%s</a>' % (t["index"], esc(t["label"])) for t in towns if t["label"] in entry))
        if bosses:
            li.append("boss " + ", ".join('<a href="#boss-%d">%s</a>' % (b["ai"], esc(b["name"])) for b in bosses))
        if exits:
            li.append("leads out to " + ", ".join('<a href="#town-%d">%s</a>' % (t["index"], esc(t["label"])) for t in towns if t["label"] in exits))
        if nxt:
            li.append("doors on to " + ", ".join('<a href="#cavern-%d">cavern %d</a>' % (n, n) for n in sorted(nxt) if n <= 8))
        steps.append('<li><span class="step">%d</span><div>%s.%s</div></li>' % (
            c, "; ".join(li), (' <span class="ki">Key items here: %s.</span>' % ", ".join(keyitems)) if keyitems else ""))
    side = [b for b in D["bosses"] if home.get(b["map"], ("",))[0] == "town"]
    for b in side:
        t = [x for x in towns if x["index"] == home[b["map"]][1]][0]
        steps.append('<li><span class="step">+</span><div><b>%s</b>: <a href="#boss-%d">%s</a> waits here, through a door in <a href="#town-%d">%s</a>. <span class="unsure">When in the journey this room opens is not read from the records.</span></div></li>' % (
            esc(maps[b["map"]]["place"]), b["ai"], esc(b["name"]), t["index"], esc(t["label"])))
    tail = [m for m in maps if m["cavern"] > 8]
    last = ""
    if tail:
        b = [boss_by_map[m["index"]] for m in tail if m["index"] in boss_by_map]
        last = '<li><span class="step">&#9733;</span><div><b>%s</b>, through the last boss door of cavern 8; %s.</div></li>' % (
            esc(tail[0]["place"]), "the final fight: " + ", ".join('<a href="#boss-%d">%s</a>' % (x["ai"], esc(x["name"])) for x in b) if b else "the end")
    return ("<p>The order of the journey as the door records draw it: which town opens onto which cavern, where each boss waits and where its maps "
            "lead out. Read top to bottom; the sage of each new town raises your level cap. <span class=\"unsure\">The order follows the cavern numbers; "
            "the side paths between caverns are listed but not ranked.</span></p>"
            '<ol class="route">%s%s</ol>' % ("".join(steps), last))


def D_town(towns, idx):
    for t in towns:
        if t["index"] == idx:
            return t["label"]
    return None


# --------------------------------------------------------------------- the page
CSS = r"""
@import url('https://fonts.googleapis.com/css2?family=Press+Start+2P&family=Atkinson+Hyperlegible:ital,wght@0,400;0,700;1,400&display=swap');
:root{
  color-scheme:dark;
  --bg:#07080d;--bg2:#0c0f17;--panel:#11151f;--panel2:#171c29;--line:#2b3247;
  --frame:#d9d9e3;--ink:#ecebe3;--dim:#a2a7ba;--faint:#6d7389;
  --gold:#ffd84a;--cyan:#5ff2f2;--red:#ff5d50;--green:#7ee36d;--mag:#e66cf0;
  --hud:#2135ad;--hudhi:#4659d6;--stone:#3b3f35;
  --head:"Press Start 2P",ui-monospace,"Courier New",monospace;
  --body:"Atkinson Hyperlegible",system-ui,-apple-system,"Segoe UI",Roboto,sans-serif;
}
*{box-sizing:border-box}
html{scroll-padding-top:100px}
body{margin:0;background:var(--bg);color:var(--ink);font:16px/1.55 var(--body);-webkit-text-size-adjust:100%}
a{color:var(--cyan);text-decoration-thickness:1px;text-underline-offset:2px}
a:hover{color:var(--gold)}
.px{image-rendering:pixelated;image-rendering:crisp-edges}
i.px{display:inline-block;background-size:100% 100%;background-repeat:no-repeat;flex:none;vertical-align:middle}
.page{padding-left:max(16px,env(safe-area-inset-left,0px));padding-right:max(16px,env(safe-area-inset-right,0px));padding-block:0 48px;max-width:1180px;margin:0 auto}
/* the title plate: the game's stone frame down both sides */
.plate{position:relative;margin:16px 0 0;padding:22px 64px 22px;background:var(--bg2);border:2px solid var(--frame);box-shadow:0 0 0 3px #000,0 0 0 4px var(--line);overflow:hidden}
.plate .stone{position:absolute;top:0;bottom:0;width:48px;background-repeat:repeat-y;background-size:48px auto;image-rendering:pixelated}
.plate .stone.l{left:0}.plate .stone.r{right:0;transform:scaleX(-1)}
.plate h1{font:normal 26px/1.3 var(--head);color:var(--gold);margin:0 0 10px;letter-spacing:2px;text-shadow:3px 3px 0 #6b2a00}
.plate p{margin:6px 0;color:var(--dim);max-width:62ch}
.plate .hero{display:block;width:100%;max-width:448px;height:auto;margin:14px 0 4px;border:2px solid #000;outline:2px solid var(--frame)}
/* the sticky bar */
nav.bar{position:sticky;top:env(safe-area-inset-top,0px);z-index:20;background:rgba(7,8,13,.96);border-bottom:2px solid var(--line);margin:0 -16px;padding:8px 16px;display:flex;gap:10px;align-items:center;flex-wrap:wrap}
nav.bar ul{list-style:none;margin:0;padding:0;display:flex;gap:4px;overflow-x:auto;scrollbar-width:none;flex:1 1 auto;min-width:0}
nav.bar ul::-webkit-scrollbar{display:none}
nav.bar a{display:block;white-space:nowrap;font:normal 10px/1 var(--head);color:var(--ink);text-decoration:none;padding:8px 9px;border:1px solid var(--line);background:var(--panel)}
nav.bar a:hover,nav.bar a.on{background:var(--hud);border-color:var(--frame);color:#fff}
nav.bar input{flex:1 1 180px;min-width:0;max-width:280px;font:15px var(--body);color:var(--ink);background:#000;border:2px solid var(--frame);padding:6px 9px;border-radius:0}
nav.bar input::placeholder{color:var(--faint)}
/* sections */
section.top{margin-top:34px}
h2{font:normal 17px/1.4 var(--head);color:var(--gold);margin:0 0 14px;padding:0 0 10px;border-bottom:2px solid var(--line);display:flex;gap:10px;align-items:center}
h2::after{content:"";flex:1;height:2px;background:linear-gradient(90deg,var(--cyan) 0 24px,transparent 24px)}
h3.sub{font:normal 12px/1.5 var(--head);color:var(--cyan);margin:26px 0 10px}
p{margin:8px 0;max-width:78ch}
.muted{color:var(--dim)}
.unsure{color:var(--dim);font-style:italic}
.unsure::before{content:"? ";font-style:normal;color:var(--mag);font-weight:700}
.tag{font:normal 9px/1 var(--head);color:var(--dim);border:1px solid var(--line);padding:5px 6px;background:#000;white-space:nowrap}
/* cards = the HUD's framed windows */
.grid{display:grid;gap:14px;grid-template-columns:repeat(auto-fill,minmax(min(100%,290px),1fr));align-items:start}
.grid.towns{grid-template-columns:repeat(auto-fill,minmax(min(100%,460px),1fr))}
.grid.bosses{grid-template-columns:repeat(auto-fill,minmax(min(100%,400px),1fr))}
.grid.enemies{grid-template-columns:repeat(auto-fill,minmax(min(100%,250px),1fr))}
.card{background:var(--panel);border:2px solid var(--frame);box-shadow:0 0 0 2px #000,0 0 0 3px var(--line);padding:12px 14px 14px;min-width:0}
.card header{display:flex;gap:12px;align-items:center;margin:-2px 0 8px;flex-wrap:wrap}
.card h3,.card h4{font:normal 11px/1.5 var(--head);color:var(--gold);margin:0;flex:1 1 auto;min-width:0}
.card h4 sup{color:var(--faint);font-family:var(--body);font-size:12px;cursor:help}
.card .effect{color:var(--ink);font-weight:700}
.card .note{color:var(--dim);font-size:15px}
.card .where,.card .sage{font-size:15px}
.card blockquote{margin:10px 0 0;padding:8px 10px;border-left:3px solid var(--hud);background:#0a0c14;color:var(--dim);font-style:italic;font-size:15px}
dl.stats{display:flex;flex-wrap:wrap;gap:6px;margin:6px 0 8px}
dl.stats div{display:flex;border:1px solid var(--frame);background:#000}
dl.stats dt{background:var(--hud);color:#fff;font-size:13px;padding:2px 7px;font-weight:700}
dl.stats dd{margin:0;padding:2px 8px;color:var(--gold);font-variant-numeric:tabular-nums;font-weight:700}
ul.prices,ul.stock,ul.caps{list-style:none;margin:8px 0 0;padding:0;display:flex;flex-wrap:wrap;gap:5px}
ul.prices li{display:flex;border:1px solid var(--line);background:var(--panel2);font-size:14px}
ul.prices li a{padding:2px 6px;text-decoration:none;color:var(--ink)}
ul.prices li b{padding:2px 6px;background:#000;color:var(--gold);font-variant-numeric:tabular-nums}
ul.prices li.best b,td.best{color:var(--green)}
ul.stock{flex-direction:column;gap:2px}
ul.stock li{display:flex;gap:8px;align-items:center;font-size:15px;border-bottom:1px dotted var(--line);padding:2px 0}
ul.stock li a{flex:1;color:var(--ink);text-decoration:none}
ul.stock li b{color:var(--gold);font-variant-numeric:tabular-nums}
ul.caps{flex-direction:column}
.shops{display:grid;grid-template-columns:repeat(auto-fit,minmax(min(100%,200px),1fr));gap:10px 18px}
.shop h4{font:normal 9px/1.6 var(--head);color:var(--cyan);margin:8px 0 2px}
.kinds{color:var(--dim);font-size:14px;margin:6px 0}
img.shot{display:block;width:100%;height:auto;border:2px solid #000;outline:1px solid var(--line);background:#000}
.gallery{display:grid;grid-template-columns:repeat(auto-fill,minmax(min(100%,150px),1fr));gap:8px;margin-top:10px}
.gallery figure{margin:0}
.gallery figcaption{font-size:12px;color:var(--dim);margin-top:2px}
.drops{font-size:14px;margin:4px 0}
.drops span,.maplist span{font:normal 8px/1 var(--head);color:var(--cyan);margin-right:6px}
/* tables */
.tw{overflow-x:auto;max-width:100%;margin:8px 0;-webkit-overflow-scrolling:touch}
table{border-collapse:collapse;font-variant-numeric:tabular-nums;font-size:14px}
th,td{padding:3px 8px;border:1px solid var(--line);text-align:right;white-space:nowrap}
th{color:var(--dim);font-weight:700;text-align:left;background:var(--panel2)}
thead th{color:var(--cyan);text-align:right}
table.mini td{color:var(--gold)}
table.wide{background:var(--panel)}
table.matrix th i.px{margin-right:6px}
td.no{color:var(--faint);text-align:center}
table.dmg{width:100%}
table.dmg td{color:var(--gold)}
/* caverns and maps */
section.cavern{margin:22px 0 30px;padding-top:6px;border-top:1px dashed var(--line)}
figure.map{margin:16px 0 0;background:var(--panel);border:2px solid var(--frame);box-shadow:0 0 0 2px #000,0 0 0 3px var(--line);padding:10px 12px}
figure.map figcaption{display:flex;flex-wrap:wrap;gap:4px 10px;align-items:baseline;margin-bottom:8px}
figure.map figcaption b{font:normal 10px/1.5 var(--head);color:var(--gold)}
button.zoom{margin-left:auto;font:normal 9px/1 var(--head);color:#fff;background:var(--hud);border:1px solid var(--frame);padding:7px 9px;cursor:pointer}
button.zoom[aria-expanded=true]{background:var(--red)}
.mapscroll{overflow:hidden;background:#05060a;border:1px solid #000}
.mapinner{position:relative;width:100%;aspect-ratio:var(--ar)}
.mapinner img{position:absolute;inset:0;width:100%;height:100%;display:block}
figure.map.zoomed .mapscroll{overflow:auto;max-height:80vh}
figure.map.zoomed .mapinner{width:var(--w);aspect-ratio:auto;height:var(--h)}
figure.map.zoomed img{image-rendering:pixelated}
.pin{position:absolute;transform:translate(-50%,-50%);width:6px;height:6px;border-radius:50%;pointer-events:none}
.pin em{display:none}
.pin.door{background:var(--cyan);box-shadow:0 0 0 1px #000}
.pin.door.boss{background:var(--red)}
.pin.item{background:var(--gold);box-shadow:0 0 0 1px #000}
.pin.item i.px{display:none}
figure.map.zoomed .pin{width:auto;height:auto;border-radius:0;background:none;box-shadow:none;display:flex;flex-direction:column;align-items:center;gap:1px}
figure.map.zoomed .pin em{display:block;font:normal 9px/1.2 var(--body);font-weight:700;font-style:normal;color:#000;padding:1px 4px;white-space:nowrap;border:1px solid #000}
figure.map.zoomed .pin.door em{background:var(--cyan)}
figure.map.zoomed .pin.door.boss em{background:var(--red);color:#fff}
figure.map.zoomed .pin.door.locked em{border:1px dashed #fff;outline:1px solid #000}
figure.map.zoomed .pin.item em{background:var(--gold)}
figure.map.zoomed .pin.item i.px{display:block}
.maplist{font-size:13px;color:var(--dim);margin:6px 0 0;max-width:none}
/* bosses */
.card.boss img.shot{margin-bottom:10px}
.card.boss .rule{font-weight:700}
.lvl{display:flex;gap:12px;align-items:center;flex-wrap:wrap;background:var(--panel);border:1px solid var(--line);padding:8px 12px;max-width:520px}
.lvl label{font:normal 10px/1 var(--head);color:var(--cyan)}
.lvl output{color:var(--gold);margin-left:6px}
.lvl input{flex:1;min-width:160px;accent-color:var(--gold)}
/* route */
ol.route{list-style:none;margin:12px 0;padding:0;display:grid;gap:8px}
ol.route li{display:flex;gap:12px;align-items:flex-start;background:var(--panel);border:1px solid var(--line);padding:10px 12px}
ol.route .step{flex:none;font:normal 12px/1 var(--head);color:#000;background:var(--gold);width:30px;height:30px;display:grid;place-items:center;border:2px solid #000;outline:1px solid var(--gold)}
ol.route .ki{display:block;color:var(--dim);font-size:14px;margin-top:3px}
.hidden{display:none!important}
#nohit{display:none;color:var(--dim);margin:16px 0}
footer{margin-top:40px;color:var(--faint);font-size:13px;border-top:1px solid var(--line);padding-top:12px}
@media (max-width:520px){
  .plate{padding:16px 16px 16px 30px}
  .plate .stone{width:20px;background-size:20px auto}
  .plate .stone.r{display:none}
  .plate h1{font-size:18px}
  h2{font-size:13px}
  nav.bar a{font-size:9px;padding:7px 7px}
  .card{padding:10px 11px 12px}
}
"""

JS = r"""
(function(){
try{
  var q=document.getElementById('q'),none=document.getElementById('nohit');
  function filt(){
    var t=(q.value||'').trim().toLowerCase(),hits=0;
    document.querySelectorAll('[data-search]').forEach(function(el){
      var inner=el.querySelector('[data-search]');
      var ok=!t||el.getAttribute('data-search').indexOf(t)>=0;
      if(!ok&&inner){ok=Array.prototype.some.call(el.querySelectorAll('[data-search]'),function(c){return c.getAttribute('data-search').indexOf(t)>=0;});}
      if(ok&&!inner)hits++;
      el.classList.toggle('hidden',!ok);
    });
    document.querySelectorAll('.cavern[data-search]').forEach(function(sec){
      if(!t)return;
      var own=sec.getAttribute('data-search').indexOf(t)>=0;
      if(own){sec.classList.remove('hidden');sec.querySelectorAll('[data-search]').forEach(function(c){c.classList.remove('hidden');});}
    });
    document.querySelectorAll('section.top').forEach(function(s){
      if(!s.querySelector('[data-search]')){s.classList.toggle('hidden',!!t);return;}
      var vis=s.querySelector('[data-search]:not(.hidden)');
      s.classList.toggle('hidden',!!t&&!vis);
    });
    none.style.display=t&&!hits?'block':'none';
  }
  q.addEventListener('input',filt);
}catch(e){}
try{
  document.querySelectorAll('button.zoom').forEach(function(b){
    b.addEventListener('click',function(){
      var f=b.closest('figure');var on=!f.classList.contains('zoomed');
      f.classList.toggle('zoomed',on);b.setAttribute('aria-expanded',on?'true':'false');b.textContent=on?'Close':'Zoom';
    });
  });
}catch(e){}
try{
  var H=JSON.parse(document.getElementById('hitdata').textContent);
  var lv=document.getElementById('lvl'),out=document.getElementById('lvlv');
  function esc(s){return String(s).replace(/[&<>"]/g,function(c){return {'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;'}[c];});}
  function draw(){
    var L=+lv.value;out.textContent=L;
    document.querySelectorAll('table.dmg').forEach(function(tb){
      var b=H.boss[tb.getAttribute('data-ai')];if(!b)return;
      var row=b.hits[L],weak=row.some(function(h){return h[0]>=0&&h[1]!==h[0];});
      var s='<tr><th></th><th>A hit</th>'+(weak?'<th>Weak point</th>':'')+'<th>Hits</th></tr>';
      row.forEach(function(h,i){
        if(h[0]<0)return;var m=Math.max(h[0],h[1]);
        s+='<tr><th>'+esc(H.names[i])+'</th><td>'+(h[0]>0?h[0]:'none')+'</td>'+(weak?'<td>'+h[1]+'</td>':'')+'<td>'+(m>0?Math.ceil(b.hp/m):'&ndash;')+'</td></tr>';
      });
      tb.innerHTML=s;
    });
  }
  lv.addEventListener('input',draw);
}catch(e){}
try{
  var links=document.querySelectorAll('nav.bar ul a');
  if('IntersectionObserver' in window){
    var io=new IntersectionObserver(function(es){es.forEach(function(e){if(e.isIntersecting){links.forEach(function(a){a.classList.toggle('on',a.getAttribute('href')==='#'+e.target.id);});}});},{rootMargin:'-30% 0px -60% 0px'});
    document.querySelectorAll('section.top').forEach(function(s){io.observe(s);});
  }
}catch(e){}
})();
"""


def render_page(sec, P, stone, hero, hit_data, names, D):
    nav = "".join('<li><a href="#%s">%s</a></li>' % (sid, esc(title)) for sid, title, _, _ in sec)
    body = []
    for sid, title, icon, content in sec:
        body.append('<section class="top" id="%s"><h2>%s<span>%s</span></h2>%s</section>' % (sid, icon, esc(title), content))
    stone_css = ""
    if stone is not None:
        stone_css = ".plate .stone{background-image:url(%s)}" % uri(stone)
    hero_img = '<img class="px hero" src="%s" width="224" height="144" alt="Muralla, as the port draws it">' % uri(hero) if hero is not None else ""
    hits = json.dumps({"boss": {str(k): v for k, v in hit_data.items()}, "names": names}, separators=(",", ":"))
    missing = '<p class="unsure">Some tables could not be read from these game files: %s.</p>' % esc(D["missing"]) if D["missing"] else ""
    return "".join([
        "<title>Zeliard Field Guide</title>\n",
        '<meta name="claude:viewport-fit-sides" content="cover">\n',
        "<style>", CSS, stone_css, "\n", P.stylesheet(), "</style>\n",
        '<div class="page">',
        '<header class="plate"><span class="stone l"></span><span class="stone r"></span>',
        "<h1>ZELIARD</h1><p><b>Field guide.</b> Every name, number and picture on this page was read out of your own copy of the game (DOS, 1990) by the "
        "decomp port's legend: the shops' own price tables and words, each boss's and each cavern's own data, the maps drawn from their real tiles.</p>"
        "<p>Where the port has had to name or guess something, the page says so: a <sup>&dagger;</sup> marks a name the game never gives, "
        '<span class="unsure">grey italics</span> mark what is uncertain.</p>',
        missing, hero_img, "</header>",
        '<nav class="bar" aria-label="Sections"><ul>%s</ul><input id="q" type="search" placeholder="Filter: potion, Tumba, slime..." aria-label="Filter the guide"></nav>' % nav,
        '<p id="nohit">Nothing matches that filter.</p>',
        "".join(body),
        "<footer>Generated by tools/guide in the Zeliard decomp project from the player's own game files. "
        "The pictures and texts belong to the game; this page is for your own use.</footer>",
        "</div>",
        '<script type="application/json" id="hitdata">%s</script>' % hits.replace("</", "<\\/"),
        "<script>", JS, "</script>\n",
    ])


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--game", default=os.path.join(ROOT, "zeliard"), help="the game folder (ZELRES*.SAR, STICK.BIN ...)")
    ap.add_argument("--out", default=os.path.expanduser("~/sessions/zeliard/guide"), help="output folder (outside the repository)")
    ap.add_argument("--work", help="scratch folder for the exporter's files (kept); default: a temporary one, deleted")
    ap.add_argument("--keep-work", action="store_true")
    a = ap.parse_args()
    for p in (a.out, a.work):
        if p and os.path.realpath(p).startswith(os.path.realpath(ROOT) + os.sep):
            sys.exit("refusing to write game-derived files inside the repository: %s" % p)
    build(a)


if __name__ == "__main__":
    main()
