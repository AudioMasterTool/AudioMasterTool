#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
Genera los manuales de AudioMasterTool:

  docs/Manual-AudioMasterTool.html   manual interactivo (un solo archivo, con buscador)
  docs/Folleto-AudioMasterTool.pdf   folleto con todo lo que hace el programa

Fuentes (todo dentro del repositorio):
  resources/help/ayuda.md            el texto de la ayuda del programa (el mismo que la página «Ayuda»)
  resources/learn/aprender.md        el curso de autoproducción (el mismo que la página «Aprender»)
  docs/fuente/pedales.json           pedales, mandos y presets (AudioMasterTool --export-pedals docs/fuente/pedales.json)
  docs/fuente/posibilidades.md       qué se puede hacer combinando herramientas
  src/MainComponent.cpp              la lista de herramientas (título, subtítulo y descripción)
  CMakeLists.txt                     el número de versión
  docs/fuente/capturas/<id>.png      capturas de cada página (AudioMasterTool --snapshot carpeta)
  docs/fuente/iconos/<id>.png        iconos de cada herramienta (AudioMasterTool --export-icons carpeta)
  resources/fonts                    tipografías (SIL OFL), incrustadas en el HTML

Uso:  python docs/fuente/generar_manuales.py [--sin-pdf]
El PDF se imprime con Google Chrome o Microsoft Edge en modo sin ventana. Pillow (opcional) reduce las capturas a JPEG.
"""
import base64, html, io, json, os, re, shutil, subprocess, sys, tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SRC = Path(__file__).resolve().parent
OUT = ROOT / "docs"

# ---------------------------------------------------------------------------------------------
def version():
    m = re.search(r"project\(AudioMasterTool VERSION ([0-9.]+)", (ROOT / "CMakeLists.txt").read_text(encoding="utf-8"))
    return m.group(1) if m else "?"

def tools():
    """Herramientas tal como aparecen en Inicio (id, título, subtítulo, descripción)."""
    text = (ROOT / "src" / "MainComponent.cpp").read_text(encoding="utf-8")
    block = text[text.index("const Tool tools[]"):]
    block = block[:block.index("};")]
    out = []
    for m in re.finditer(r'\{\s*"(\w+)",\s*"([^"]*)",\s*"([^"]*)",\s*"([^"]*)",\s*ui::Icon::\w+\s*\}', block, re.S):
        out.append({"id": m.group(1), "title": m.group(2), "subtitle": m.group(3), "description": m.group(4)})
    return out

def help_sections():
    """ayuda.md → {título: [líneas]} en orden."""
    sections, current = {}, None
    for line in (ROOT / "resources" / "help" / "ayuda.md").read_text(encoding="utf-8").splitlines():
        if line.startswith("# "):
            current = line[2:].strip()
            sections[current] = []
        elif current is not None:
            sections[current].append(line)
    return sections

def lessons():
    """aprender.md → [(título, [líneas])] en orden."""
    out = []
    for line in (ROOT / "resources" / "learn" / "aprender.md").read_text(encoding="utf-8").splitlines():
        if line.startswith("# "):
            out.append((line[2:].strip(), []))
        elif out:
            out[-1][1].append(line)
    return out

def pedals():
    p = SRC / "pedales.json"
    return json.loads(p.read_text(encoding="utf-8")) if p.exists() else {"pedals": [], "presets": []}

# ---------------------------------------------------------------------------------------------
# Markdown reducido de la ayuda → HTML
def inline(text):
    t = html.escape(text, quote=False)
    t = re.sub(r"`([^`]+)`", r"<code>\1</code>", t)
    t = re.sub(r"\*\*(.+?)\*\*", r"<strong>\1</strong>", t)
    t = re.sub(r"(?<![\w*])\*(?!\s)(.+?)(?<!\s)\*(?![\w*])", r"<em>\1</em>", t)
    t = re.sub(r"\b(Ctrl|Alt|Mayús|Supr|Esc|Espacio|F1|Re Pág|Av Pág)\b(?![^<]*</strong>)", r"<kbd>\1</kbd>", t)
    return t

def md_to_html(lines, sub_level=3, collapsible=False):
    out, para, listing, code = [], [], None, None
    def flush_para():
        if para:
            out.append("<p>" + inline(" ".join(para)) + "</p>")
            para.clear()
    def close_list():
        nonlocal listing
        if listing:
            out.append(f"</{listing}>")
            listing = None
    open_details = False
    for raw in lines:
        line = raw.rstrip()
        if code is not None:
            if line.startswith("```"):
                out.append("<pre><code>" + html.escape("\n".join(code)) + "</code></pre>")
                code = None
            else:
                code.append(line)
            continue
        if line.startswith("```"):
            flush_para(); close_list(); code = []
            continue
        if line.startswith("## "):
            flush_para(); close_list()
            title = line[3:].strip()
            if collapsible:
                if open_details:
                    out.append("</div></details>")
                out.append(f'<details open class="sub"><summary><h{sub_level}>{inline(title)}</h{sub_level}></summary><div class="sub-body">')
                open_details = True
            else:
                out.append(f"<h{sub_level}>{inline(title)}</h{sub_level}>")
            continue
        m_ul = re.match(r"^- (.*)", line)
        m_ol = re.match(r"^\d+\. (.*)", line)
        if m_ul or m_ol:
            flush_para()
            kind = "ul" if m_ul else "ol"
            if listing != kind:
                close_list(); out.append(f"<{kind}>"); listing = kind
            out.append("<li>" + inline((m_ul or m_ol).group(1)) + "</li>")
            continue
        if not line.strip():
            flush_para(); close_list()
            continue
        close_list()
        para.append(line.strip())
    flush_para(); close_list()
    if open_details:
        out.append("</div></details>")
    return "\n".join(out)

def plain(lines):
    return re.sub(r"[*`#]", "", " ".join(l for l in lines if l.strip()))

# ---------------------------------------------------------------------------------------------
def data_uri(path, max_width=None, quality=82, crop_sidebar=False):
    data = path.read_bytes()
    mime = "image/png"
    if max_width:
        try:
            from PIL import Image
            img = Image.open(io.BytesIO(data)).convert("RGB")
            if crop_sidebar and img.width >= 1200:
                # Sin la barra lateral ni la barra de estado: la página sola (para el folleto)
                side = round(img.width * 226 / 1600)
                img = img.crop((side, 0, img.width, img.height - round(img.height * 25 / 1000)))
            if img.width > max_width:
                img = img.resize((max_width, round(img.height * max_width / img.width)), Image.LANCZOS)
            buf = io.BytesIO()
            img.save(buf, "JPEG", quality=quality, optimize=True, progressive=True)
            data, mime = buf.getvalue(), "image/jpeg"
        except ImportError:
            pass
    return f"data:{mime};base64," + base64.b64encode(data).decode("ascii")

def font_face(name, file, weight):
    p = ROOT / "resources" / "fonts" / file
    if not p.exists():
        return ""
    b64 = base64.b64encode(p.read_bytes()).decode("ascii")
    return f"@font-face{{font-family:'{name}';src:url(data:font/ttf;base64,{b64}) format('truetype');font-weight:{weight};font-display:swap}}"

def fonts_css():
    return "\n".join([
        font_face("Chakra Petch", "ChakraPetch-Regular.ttf", 400),
        font_face("Chakra Petch", "ChakraPetch-SemiBold.ttf", 600),
        font_face("Chakra Petch", "ChakraPetch-Bold.ttf", 700),
        font_face("Cinzel Decorative", "CinzelDecorative-Bold.ttf", 700),
        font_face("Share Tech Mono", "ShareTechMono-Regular.ttf", 400),
    ])

def image(kind, tool_id, max_width=None, crop_sidebar=False):
    for ext in (".png", ".jpg", ".jpeg"):
        p = SRC / kind / (tool_id + ext)
        if p.exists():
            return data_uri(p, max_width, crop_sidebar=crop_sidebar)
    return None

# ---------------------------------------------------------------------------------------------
GROUPS = [
    ("empezar", "Empezar", ["audio", "devices", "help", "learn"]),
    ("crear", "Crear música", ["studio", "drums", "score", "compose", "instruments", "content"]),
    ("practicar", "Practicar y analizar", ["practice", "analysis", "separator", "tuner", "metronome"]),
    ("publicar", "Editar y publicar", ["editor", "mastering", "converter", "tags", "internet"]),
    ("pinchar", "Pinchar", ["dj"]),
    ("programa", "El programa", ["about"]),
]
HELP_FOR = {
    "studio": ["Estudio", "Pedalera y efectos", "Voz: afinación y efectos"], "drums": ["Caja de ritmos"],
    "score": ["Partituras"], "practice": ["Práctica"], "analysis": ["Analizar"], "mastering": ["Masterizar"],
    "compose": ["Composición"], "editor": ["Editor de audio"], "dj": ["Mesa de DJ"], "tags": ["Etiquetas"],
    "separator": ["Separar pistas"], "internet": ["Descargas"], "instruments": ["Instrumentos"],
    "content": ["Biblioteca descargable"], "metronome": ["Metrónomo"], "tuner": ["Afinador"],
    "converter": ["Conversor"], "devices": ["Dispositivos"], "audio": ["Ajustes de audio"],
    "about": ["Actualizaciones"], "help": ["Ayuda con Alt y F1"], "learn": ["Aprender"],
}
GOALS = [
    ("Grabar una canción por pistas", "studio"), ("Afinar mi voz", "studio"), ("Hacer un ritmo de batería", "drums"),
    ("Escribir una partitura o tablatura", "score"), ("Pasar una grabación a partitura", "score"),
    ("Buscar acordes que suenen bien", "compose"), ("Aprender un solo más despacio", "practice"),
    ("Sacar los acordes y el tempo de una canción", "analysis"), ("Quitar la voz (karaoke)", "separator"),
    ("Afinar la guitarra", "tuner"), ("Practicar con metrónomo", "metronome"), ("Recortar o quitar ruido de un audio", "editor"),
    ("Dejar mi mezcla lista para publicar", "mastering"), ("Pasar archivos a MP3 o FLAC", "converter"),
    ("Poner título y carátula a mis canciones", "tags"), ("Bajar el audio de un vídeo", "internet"),
    ("Pinchar y grabar una sesión", "dj"), ("Que la música se mezcle sola (Auto DJ)", "dj"), ("Tocar instrumentos virtuales", "instruments"),
    ("Descargar instrumentos gratuitos", "content"), ("Conectar mi teclado MIDI", "devices"),
    ("Aprender a producir mis canciones", "learn"),
]
EXTRA = [("ia", "Usar con una IA"), ("atajos", "Atajos de teclado"), ("problemas", "Problemas frecuentes"),
         ("datos", "Dónde se guarda todo"), ("licencias", "Licencias")]

def slug(s):
    s = s.lower()
    for a, b in zip("áéíóúüñ", "aeiouun"):
        s = s.replace(a, b)
    return re.sub(r"[^a-z0-9]+", "-", s).strip("-")

# ---------------------------------------------------------------------------------------------
def build_manual(ver, tl, helps):
    by_id = {t["id"]: t for t in tl}
    nav, chapters, search_index = [], [], []
    hero_shot = image("capturas", "home", 1600) or image("capturas", "dj", 1600)

    # Primeros pasos
    intro = helps.get("Primeros pasos", [])
    chapters.append('<section class="chapter" id="primeros-pasos" data-title="Primeros pasos">\n'
                    '<div class="chapter-head"><div class="badge">1</div><div><h2>Primeros pasos</h2>'
                    '<p class="sub">Lo imprescindible para empezar a sonar</p></div></div>\n<div class="prose">'
                    + md_to_html(intro, collapsible=True) + '</div></section>')
    search_index.append({"id": "primeros-pasos", "t": "Primeros pasos", "x": plain(intro)})

    for gid, gname, ids in GROUPS:
        items = []
        for tid in ids:
            t = by_id.get(tid)
            if t is None:
                continue
            body, texts = [], []
            for name in HELP_FOR.get(tid, []):
                lines = helps.get(name)
                if lines is None:
                    continue
                texts.append(plain(lines))
                if name != t["title"] and len(HELP_FOR[tid]) > 1 and name != HELP_FOR[tid][0]:
                    body.append(f'<h3 class="part">{html.escape(name)}</h3>')
                body.append(md_to_html(lines, sub_level=4, collapsible=True))
            icon = image("iconos", tid)
            shot = image("capturas", tid, 1500)
            sid = slug(t["title"])
            title = html.escape(t["title"])
            icon_html = '<img class="icon" src="' + icon + '" alt="">' if icon else '<div class="badge">&#9835;</div>'
            shot_html = ('<figure class="shot"><img src="' + shot + '" alt="Página ' + title + '" loading="lazy"><figcaption>'
                         + title + ' · clic para ampliar</figcaption></figure>') if shot else ""
            chapters.append('<section class="chapter" id="' + sid + '" data-title="' + title + '" data-group="' + gid + '">\n'
                            + '<div class="chapter-head">' + icon_html + '<div><h2>' + title + '</h2><p class="sub">'
                            + html.escape(t["subtitle"]) + '</p></div></div>\n<p class="lead">' + html.escape(t["description"]) + '</p>\n'
                            + shot_html + '\n<div class="prose">' + "".join(body) + '</div></section>')
            search_index.append({"id": sid, "t": t["title"], "x": t["subtitle"] + " " + t["description"] + " " + " ".join(texts)})
            items.append((sid, t["title"], icon))
        if gid == "empezar":
            items.insert(0, ("primeros-pasos", "Primeros pasos", None))
        nav.append((gname, items))

    # Qué puedes hacer, pedales y el curso
    help_owner = {}
    for tid, names in HELP_FOR.items():
        for n in names:
            help_owner.setdefault(n, tid)
    extra_items = []
    pos = SRC / "posibilidades.md"
    if pos.exists():
        lines = pos.read_text(encoding="utf-8").splitlines()
        chapters.append('<section class="chapter" id="posibilidades" data-title="Qué puedes hacer">\n<div class="chapter-head"><div class="badge">&#9733;</div>'
                        '<div><h2>Qué puedes hacer</h2><p class="sub">Las herramientas combinadas, de principio a fin</p></div></div>\n<div class="prose">'
                        + md_to_html(lines, collapsible=True) + '</div></section>')
        search_index.append({"id": "posibilidades", "t": "Qué puedes hacer", "x": plain(lines)})
        extra_items.append(("posibilidades", "Qué puedes hacer", None))
    pdata = pedals()
    if pdata["pedals"]:
        chapters.append('<section class="chapter" id="pedales" data-title="Pedales y presets">\n<div class="chapter-head">'
                        + ('<img class="icon" src="' + image("iconos", "studio") + '" alt="">' if image("iconos", "studio") else '<div class="badge">FX</div>')
                        + '<div><h2>Pedales y presets</h2><p class="sub">Todos los efectos, sus mandos y las pedaleras de fábrica</p></div></div>\n<div class="prose wide">'
                        + pedals_html(pdata) + '</div></section>')
        search_index.append({"id": "pedales", "t": "Pedales y presets",
                             "x": " ".join(p["name"] + " " + p["help"] + " " + " ".join(q["name"] + " " + q.get("help", "") for q in p["params"]) for p in pdata["pedals"])
                                  + " " + " ".join(pr["name"] + " " + pr.get("description", "") for pr in pdata["presets"])})
        extra_items.append(("pedales", "Pedales y presets", None))
    course, course_text = course_html(lessons(), by_id, help_owner)
    learn_tool = by_id.get("learn")
    chapters.append('<section class="chapter" id="curso" data-title="Curso de autoproducción">\n<div class="chapter-head">'
                    + ('<img class="icon" src="' + image("iconos", "learn") + '" alt="">' if image("iconos", "learn") else '<div class="badge">&#9835;</div>')
                    + '<div><h2>Curso de autoproducción</h2><p class="sub">El curso completo de la página «Aprender»: de la idea a publicar</p></div></div>\n'
                    + '<p class="lead">' + (html.escape(learn_tool["description"]) if learn_tool else "") + ' Cada lección termina con una práctica que enlaza con la herramienta.</p>'
                    + '<div class="prose">' + course + '</div></section>')
    search_index.append({"id": "curso", "t": "Curso de autoproducción", "x": course_text})
    extra_items.append(("curso", "Curso de autoproducción", None))
    nav.append(("Profundizar", extra_items))

    # Referencia
    ref_items = []
    for rid, name in EXTRA:
        lines = helps.get(name)
        if lines is None:
            continue
        if rid == "problemas":
            body = faq_html(lines)
        elif rid == "atajos":
            body = shortcuts_html(lines)
        else:
            body = md_to_html(lines, sub_level=3)
        badge = "&#9000;" if rid == "atajos" else "?" if rid == "problemas" else "&#167;"
        chapters.append('<section class="chapter" id="' + rid + '" data-title="' + html.escape(name) + '">\n<div class="chapter-head"><div class="badge">'
                        + badge + '</div><div><h2>' + html.escape(name) + '</h2></div></div>\n<div class="prose">' + body + '</div></section>')
        search_index.append({"id": rid, "t": name, "x": plain(lines)})
        ref_items.append((rid, name, None))
    nav.append(("Referencia", ref_items))

    nav_html = []
    for gname, items in nav:
        nav_html.append(f'<div class="nav-group"><div class="nav-title">{html.escape(gname)}</div>')
        for sid, title, icon in items:
            ic = '<img src="' + icon + '" alt="">' if icon else '<span class="dot"></span>'
            nav_html.append('<a href="#' + sid + '" data-target="' + sid + '">' + ic + '<span>' + html.escape(title) + '</span></a>')
        nav_html.append("</div>")

    goals_html = "".join(
        '<button class="goal" data-go="' + slug(by_id[g[1]]["title"]) + '">' + html.escape(g[0]) + '<span>'
        + html.escape(by_id[g[1]]["title"]) + ' &#8594;</span></button>'
        for g in GOALS if g[1] in by_id)

    card_list = []
    for t in tl:
        ic = image("iconos", t["id"])
        img = '<img src="' + ic + '" alt="">' if ic else ""
        card_list.append('<a class="card" href="#' + slug(t["title"]) + '">' + img + "<strong>" + html.escape(t["title"])
                         + "</strong><span>" + html.escape(t["subtitle"]) + "</span></a>")
    cards = "".join(card_list)

    template = (SRC / "plantilla-manual.html").read_text(encoding="utf-8")
    page = (template.replace("{{FONTS}}", fonts_css()).replace("{{VERSION}}", ver)
            .replace("{{NAV}}", "\n".join(nav_html)).replace("{{GOALS}}", goals_html).replace("{{CARDS}}", cards)
            .replace("{{HERO}}", '<img class="hero-shot" src="' + hero_shot + '" alt="AudioMasterTool">' if hero_shot else "")
            .replace("{{CHAPTERS}}", "\n".join(chapters))
            .replace("{{INDEX}}", json.dumps(search_index, ensure_ascii=False))
            .replace("{{NUM_TOOLS}}", str(len(tl))))
    OUT.mkdir(exist_ok=True)
    (OUT / "Manual-AudioMasterTool.html").write_text(page, encoding="utf-8")
    return OUT / "Manual-AudioMasterTool.html"

def number(v):
    s = ("%.2f" % v).rstrip("0").rstrip(".")
    return s.replace(".", ",").replace("-", "−")

def param_value(prm, v):
    if prm.get("choices"):
        i = int(round(v))
        return prm["choices"][i] if 0 <= i < len(prm["choices"]) else str(i)
    if prm.get("toggle"):
        return "encendido" if v >= 0.5 else "apagado"
    unit = prm.get("unit", "")
    if unit == "%":
        return number(v * 100) + " %"
    return number(v) + (" " + unit if unit else "")

def pedals_html(data):
    """Referencia de pedales (agrupados por tipo) y presets de fábrica."""
    order, by_cat = [], {}
    for p in data["pedals"]:
        if p["category"] not in by_cat:
            order.append(p["category"]); by_cat[p["category"]] = []
        by_cat[p["category"]].append(p)
    out = ['<p class="lead">' + str(len(data["pedals"])) + ' efectos incluidos, que se encadenan en la pedalera de cada pista del Estudio, '
           'en la del máster y en el panel Procesar del Editor de audio. Además se pueden usar plugins VST3 de efecto. '
           'Los datos de esta página salen del propio programa: nombres, rangos y valores iniciales son los reales.</p>',
           '<div class="tip">Doble clic en un mando lo devuelve a su valor inicial. Con <kbd>Alt</kbd> sobre cualquier mando, el programa explica qué hace.</div>']
    for cat in order:
        out.append('<h3 class="part">' + html.escape(cat) + '</h3><div class="pedals">')
        for p in by_cat[cat]:
            colour = "#" + p["colour"][-6:] if p.get("colour") else "#5a4630"
            help_text = p["help"].split(": ", 1)[1] if ": " in p["help"] else p["help"]
            rows = []
            for prm in p["params"]:
                what = prm.get("help", "")
                what = what.split(": ", 1)[1] if ": " in what else what
                what = what[:1].upper() + what[1:]
                if prm.get("choices"):
                    rng = " · ".join(prm["choices"]) if len(prm["choices"]) <= 4 else str(len(prm["choices"])) + " opciones"
                elif prm.get("toggle"):
                    rng = "sí / no"
                else:
                    rng = param_value(prm, prm["min"]) + " a " + param_value(prm, prm["max"])
                rows.append("<tr><td><b>" + html.escape(prm["name"]) + "</b></td><td>" + html.escape(rng) + "</td><td>"
                            + html.escape(param_value(prm, prm["default"])) + "</td><td>" + html.escape(what) + "</td></tr>")
            out.append('<div class="pedal" id="pedal-' + p["id"] + '"><div class="pedal-head"><span class="swatch" style="background:' + colour + '"></span><h4>'
                       + html.escape(p["name"]) + '</h4></div><p>' + html.escape(help_text) + '</p>'
                       + '<table class="knobs"><thead><tr><th>Mando</th><th>Rango</th><th>Inicial</th><th>Qué hace</th></tr></thead><tbody>'
                       + "".join(rows) + '</tbody></table></div>')
        out.append('</div>')
    presets = data["presets"]
    if presets:
        out.append('<h3 class="part">Presets de fábrica (' + str(len(presets)) + ')</h3>'
                   '<p>Pedaleras completas listas para usar. Se cargan con el botón <b>Presets</b> de la pedalera; las de voz también desde el asistente <b>Voz fácil</b>. '
                   'Tus propias pedaleras se guardan en <em>Mis presets</em>.</p>')
        cats = []
        for pr in presets:
            if pr["category"] not in cats:
                cats.append(pr["category"])
        for cat in cats:
            out.append('<details open class="sub"><summary><h4>' + html.escape(cat) + '</h4></summary><div class="sub-body"><table class="presets"><tbody>')
            for pr in presets:
                if pr["category"] != cat:
                    continue
                group = (html.escape(pr["group"]) + " · ") if pr.get("group") else ""
                out.append('<tr><td><b>' + html.escape(pr["name"]) + '</b><small>' + group + html.escape(pr.get("description", "")) + '</small></td><td class="chain">'
                           + " → ".join(html.escape(x) for x in pr["pedals"]) + '</td></tr>')
            out.append('</tbody></table></div></details>')
    return "\n".join(out)

def course_html(lesson_list, by_id, help_owner):
    """El curso de Aprender, con las prácticas enlazadas a su capítulo."""
    out, texts = [], []
    for title, lines in lesson_list:
        section = title.startswith("Bloque")
        practices, body = [], []
        for l in lines:
            m = re.match(r"^>\s*([^|]+)\|\s*(.+)$", l)
            if m:
                practices.append((m.group(1).strip(), m.group(2).strip()))
            else:
                body.append(l)
        while body and (not body[-1].strip() or body[-1].strip() == "## Practica"):
            body.pop()
        texts.append(title + " " + plain(lines))
        prac_html = ""
        if practices:
            items = []
            for target, text in practices:
                if target.startswith("ayuda:"):
                    topic = target[6:]
                    owner = help_owner.get(topic)
                    link = ('#' + slug(by_id[owner]["title"])) if owner in by_id else '#'
                    label = 'Ayuda: ' + topic
                elif target == "home":
                    link, label = '#primeros-pasos', 'Inicio'
                else:
                    tool = by_id.get(target)
                    link = '#' + slug(tool["title"]) if tool else '#'
                    label = tool["title"] if tool else target
                items.append('<li><span>' + inline(text) + '</span><a href="' + link + '">' + html.escape(label) + ' &#8594;</a></li>')
            prac_html = '<div class="practice"><div class="practice-title">Practica</div><ul>' + "".join(items) + '</ul></div>'
        if section:
            out.append('<h3 class="part">' + html.escape(title) + '</h3>' + md_to_html(body, sub_level=4))
        else:
            out.append('<details class="sub lesson"><summary><h4>' + html.escape(title) + '</h4></summary><div class="sub-body">'
                       + md_to_html(body, sub_level=5) + prac_html + '</div></details>')
    return "\n".join(out), " ".join(texts)

def faq_html(lines):
    out, intro, current, body = [], [], None, []
    def flush():
        if current:
            out.append(f'<details class="faq"><summary>{inline(current)}</summary><div>{md_to_html(body)}</div></details>')
    for l in lines:
        if l.startswith("## "):
            flush(); current, body = l[3:].strip(), []
        elif current is None:
            intro.append(l)
        else:
            body.append(l)
    flush()
    return md_to_html(intro) + "\n".join(out)

def shortcuts_html(lines):
    rows, area = [], None
    for l in lines:
        if l.startswith("## "):
            area = l[3:].strip()
        elif l.startswith("- ") and area:
            for part in re.split(r"\s+·\s+", l[2:]):
                m = re.match(r"(.*?\*\*[^*]+\*\*(?:\s*(?:/|y|o|–)\s*\*\*[^*]+\*\*)*)\s+(.*)", part.strip())
                keys, what = (m.group(1), m.group(2)) if m else (part, "")
                rows.append(f'<tr><td class="area">{html.escape(area)}</td><td class="keys">{inline(keys)}</td><td>{inline(what)}</td></tr>')
    return ('<input class="filter" id="shortcutFilter" type="search" placeholder="Filtrar atajos (por ejemplo «deshacer» o «DJ»)...">'
            '<table class="shortcuts" id="shortcuts"><thead><tr><th>Dónde</th><th>Tecla</th><th>Qué hace</th></tr></thead><tbody>'
            + "".join(rows) + "</tbody></table>")

# ---------------------------------------------------------------------------------------------
def build_brochure(ver, tl):
    by_id = {t["id"]: t for t in tl}
    def shot(tid, w=1400):
        # La portada lleva la captura entera (con la barra lateral); el resto, solo la página
        return image("capturas", tid, w, crop_sidebar=(tid != "home")) or ""
    def icon(tid):
        return image("iconos", tid) or ""
    template = (SRC / "plantilla-folleto.html").read_text(encoding="utf-8")
    def tile(tid):
        t = by_id.get(tid)
        if not t:
            return ""
        return ('<div class="tile"><img src="' + icon(tid) + '" alt=""><div><strong>' + html.escape(t["title"]) + '</strong>'
                + '<span>' + html.escape(t["subtitle"]) + '</span></div></div>')
    page = template.replace("{{FONTS}}", fonts_css()).replace("{{VERSION}}", ver).replace("{{NUM_TOOLS}}", str(len(tl)))
    page = re.sub(r"\{\{SHOT:(\w+)\}\}", lambda m: shot(m.group(1)), page)
    page = re.sub(r"\{\{ICON:(\w+)\}\}", lambda m: icon(m.group(1)), page)
    page = page.replace("{{TILES}}", "".join(tile(t["id"]) for t in tl))
    pdata = pedals()
    cats = []
    for p in pdata["pedals"]:
        if p["category"] not in cats:
            cats.append(p["category"])
    blocks = []
    for cat in cats:
        cards = []
        for p in pdata["pedals"]:
            if p["category"] != cat:
                continue
            text = p["help"].split(": ", 1)[1] if ": " in p["help"] else p["help"]
            text = text.split(". ")[0].rstrip(".") + "."
            colour = "#" + p["colour"][-6:]
            cards.append('<div class="pcard"><span class="swatch" style="background:' + colour + '"></span><div><strong>' + html.escape(p["name"])
                         + '</strong><span>' + html.escape(text) + '</span></div></div>')
        blocks.append('<div class="pcat"><div class="kicker">' + html.escape(cat) + '</div>' + "".join(cards) + '</div>')
    page = page.replace("{{PEDALS}}", "".join(blocks)).replace("{{NUM_PEDALS}}", str(len(pdata["pedals"]))).replace("{{NUM_PRESETS}}", str(len(pdata["presets"])))
    pcats = {}
    for pr in pdata["presets"]:
        pcats.setdefault(pr["category"], []).append(pr["name"])
    page = page.replace("{{PRESETS}}", "".join('<div><b>' + html.escape(c) + ' (' + str(len(n)) + ')</b>: ' + html.escape(", ".join(n[:8]) + ("..." if len(n) > 8 else "")) + '</div>'
                                               for c, n in pcats.items()))
    course = []
    n_lessons = 0
    current = None
    for title, lines in lessons():
        if title.startswith("Bloque"):
            current = {"title": title.split("·", 1)[-1].strip(), "num": title.split("·")[0].replace("Bloque", "").strip(), "lessons": []}
            course.append(current)
        elif current is not None:
            current["lessons"].append(re.sub(r"^[0-9.]+\s*·\s*", "", title))
            n_lessons += 1
    page = page.replace("{{COURSE}}", "".join('<div class="cblock"><div class="n">' + html.escape(c["num"]) + '</div><div><strong>' + html.escape(c["title"]) + '</strong><span>'
                                              + html.escape(" · ".join(c["lessons"])) + '</span></div></div>' for c in course))
    page = page.replace("{{NUM_LESSONS}}", str(n_lessons))
    counter = iter(range(2, 100))   # la portada no lleva número
    page = re.sub(r"\{\{PAGE\}\}", lambda m: str(next(counter)), page)
    tmp = SRC / "_folleto.html"
    tmp.write_text(page, encoding="utf-8")
    return tmp

def find_browser():
    candidates = [shutil.which(n) for n in ("google-chrome", "google-chrome-stable", "chromium", "chromium-browser", "msedge", "chrome")]
    for env in ("PROGRAMFILES", "PROGRAMFILES(X86)", "LOCALAPPDATA"):
        base = os.environ.get(env)
        if base:
            candidates += [os.path.join(base, "Google", "Chrome", "Application", "chrome.exe"),
                           os.path.join(base, "Microsoft", "Edge", "Application", "msedge.exe")]
    for c in candidates:
        if c and os.path.exists(c):
            return c
    return None

def print_pdf(html_file, pdf_file):
    browser = find_browser()
    if browser is None:
        print("Aviso: no se encuentra Chrome ni Edge; no se genera el PDF.")
        return False
    with tempfile.TemporaryDirectory() as profile:
        cmd = [browser, "--headless=new", "--disable-gpu", "--no-sandbox", f"--user-data-dir={profile}",
               "--no-pdf-header-footer", "--virtual-time-budget=8000", f"--print-to-pdf={pdf_file}", html_file.resolve().as_uri()]
        subprocess.run(cmd, check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=180)
    return pdf_file.exists()

def main():
    ver, tl, helps = version(), tools(), help_sections()
    missing = [t["id"] for t in tl if t["id"] not in HELP_FOR]
    if missing:
        print("Aviso: herramientas sin tema de ayuda asignado:", ", ".join(missing))
    manual = build_manual(ver, tl, helps)
    print("Manual:", manual, f"({manual.stat().st_size // 1024} KB)")
    if "--sin-pdf" not in sys.argv:
        brochure = build_brochure(ver, tl)
        pdf = OUT / "Folleto-AudioMasterTool.pdf"
        if print_pdf(brochure, pdf):
            print("Folleto:", pdf, f"({pdf.stat().st_size // 1024} KB)")
        if "--conservar-html" not in sys.argv:
            brochure.unlink(missing_ok=True)

if __name__ == "__main__":
    main()
