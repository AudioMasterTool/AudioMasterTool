#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
Genera los manuales de AudioMasterTool, en español y en inglés:

  docs/Manual-AudioMasterTool.html      manual interactivo (un solo archivo, con buscador)
  docs/Folleto-AudioMasterTool.pdf      folleto con todo lo que hace el programa
  docs/Manual-AudioMasterTool-EN.html   los mismos, en inglés
  docs/Brochure-AudioMasterTool.pdf

Fuentes (todo dentro del repositorio):
  resources/help/ayuda.md            el texto de la ayuda del programa (el mismo que la página «Ayuda»)
  resources/help/help-en.md          la ayuda en inglés (mismos temas, en el mismo orden)
  resources/learn/aprender.md        el curso de autoproducción (el mismo que la página «Aprender»)
  resources/learn/learn-en.md        el curso en inglés (mismas lecciones, en el mismo orden)
  resources/i18n/en.json             las traducciones de la interfaz (nombres de las herramientas en inglés)
  docs/fuente/pedales.json           pedales, mandos y presets (AudioMasterTool --lang es --export-pedals docs/fuente/pedales.json)
  docs/fuente/pedales-en.json        lo mismo en inglés (AudioMasterTool --lang en --export-pedals docs/fuente/pedales-en.json)
  docs/fuente/posibilidades.md       qué se puede hacer combinando herramientas (y posibilidades-en.md)
  docs/fuente/plantilla-*.html       plantillas del manual y del folleto (y las -en.html)
  src/MainComponent.cpp              la lista de herramientas (título, subtítulo y descripción)
  CMakeLists.txt                     el número de versión
  docs/fuente/capturas/<id>.png      capturas de cada página (AudioMasterTool --lang es --snapshot carpeta)
  docs/fuente/capturas-en/<id>.png   capturas en inglés (AudioMasterTool --lang en --snapshot carpeta); si falta una, se usa la española
  docs/fuente/iconos/<id>.png        iconos de cada herramienta (AudioMasterTool --export-icons carpeta)
  resources/fonts                    tipografías (SIL OFL), incrustadas en el HTML

Uso:  python docs/fuente/generar_manuales.py [--sin-pdf] [--idioma es|en]   (sin --idioma, los dos)
El PDF se imprime con Google Chrome o Microsoft Edge en modo sin ventana. Pillow (opcional) reduce las capturas a JPEG.
"""
import base64, html, io, json, os, re, shutil, subprocess, sys, tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SRC = Path(__file__).resolve().parent
OUT = ROOT / "docs"

# ---------------------------------------------------------------------------------------------
# Idioma: se elige con set_language() antes de generar cada versión
LANG = "es"
FILES = {
    "es": {"help": "ayuda.md", "learn": "aprender.md", "pedals": "pedales.json", "ideas": "posibilidades.md",
           "manual_tpl": "plantilla-manual.html", "brochure_tpl": "plantilla-folleto.html", "shots": "capturas",
           "manual": "Manual-AudioMasterTool.html", "brochure": "Folleto-AudioMasterTool.pdf"},
    "en": {"help": "help-en.md", "learn": "learn-en.md", "pedals": "pedales-en.json", "ideas": "posibilidades-en.md",
           "manual_tpl": "plantilla-manual-en.html", "brochure_tpl": "plantilla-folleto-en.html", "shots": "capturas-en",
           "manual": "Manual-AudioMasterTool-EN.html", "brochure": "Brochure-AudioMasterTool.pdf"},
}
TEXT = {
    "es": {
        "first_steps_sub": "Lo imprescindible para empezar a sonar", "page": "Página ", "zoom": " · clic para ampliar",
        "ideas": "Qué puedes hacer", "ideas_sub": "Las herramientas combinadas, de principio a fin",
        "pedals": "Pedales y presets", "pedals_sub": "Todos los efectos, sus mandos y las pedaleras de fábrica",
        "course": "Curso de autoproducción", "course_sub": "El curso completo de la página «Aprender»: de la idea a publicar",
        "course_lead": " Cada lección termina con una práctica que enlaza con la herramienta.",
        "deeper": "Profundizar", "reference": "Referencia",
        "on": "encendido", "off": "apagado", "options": " opciones", "yes_no": "sí / no", "to": " a ",
        "pedals_lead": " efectos incluidos, que se encadenan en la pedalera de cada pista del Estudio, "
                       "en la del máster y en el panel Procesar del Editor de audio. Además se pueden usar plugins VST3 de efecto. "
                       "Los datos de esta página salen del propio programa: nombres, rangos y valores iniciales son los reales.",
        "pedals_tip": "Doble clic en un mando lo devuelve a su valor inicial. Con <kbd>Alt</kbd> sobre cualquier mando, el programa explica qué hace.",
        "knob": "Mando", "range": "Rango", "default": "Inicial", "what": "Qué hace",
        "factory": "Presets de fábrica (",
        "factory_lead": "Pedaleras completas listas para usar. Se cargan con el botón <b>Presets</b> de la pedalera; las de voz también desde el asistente <b>Voz fácil</b>. "
                        "Tus propias pedaleras se guardan en <em>Mis presets</em>.",
        "help_label": "Ayuda: ", "home": "Inicio", "practice": "Practica",
        "filter": "Filtrar atajos (por ejemplo «deshacer» o «DJ»)...", "where": "Dónde", "key": "Tecla",
    },
    "en": {
        "first_steps_sub": "The essentials to start making sound", "page": "Page ", "zoom": " · click to enlarge",
        "ideas": "What you can do", "ideas_sub": "The tools combined, from start to finish",
        "pedals": "Pedals and presets", "pedals_sub": "All the effects, their controls and the factory pedalboards",
        "course": "Self-production course", "course_sub": "The complete course from the \"Learn\" page: from idea to release",
        "course_lead": " Each lesson ends with a practice task linked to the tool.",
        "deeper": "Going further", "reference": "Reference",
        "on": "on", "off": "off", "options": " options", "yes_no": "yes / no", "to": " to ",
        "pedals_lead": " built-in effects, which are chained on the pedalboard of each Studio track, "
                       "on the master and in the Audio editor's Process panel. VST3 effect plugins can be used too. "
                       "The data on this page comes from the program itself: names, ranges and initial values are the real ones.",
        "pedals_tip": "Double-click a knob to return it to its initial value. With <kbd>Alt</kbd> over any knob, the program explains what it does.",
        "knob": "Control", "range": "Range", "default": "Initial", "what": "What it does",
        "factory": "Factory presets (",
        "factory_lead": "Complete pedalboards ready to use. They load with the pedalboard's <b>Presets</b> button; the vocal ones also from the <b>Easy voice</b> assistant. "
                        "Your own pedalboards are saved in <em>My presets</em>.",
        "help_label": "Help: ", "home": "Home", "practice": "Practice",
        "filter": "Filter shortcuts (for example \"undo\" or \"DJ\")...", "where": "Where", "key": "Key",
    },
}
GROUP_NAMES = {"es": {}, "en": {"empezar": "Getting started", "crear": "Making music", "practicar": "Practise and analyse",
                                "publicar": "Edit and release", "pinchar": "DJing", "programa": "The program"}}
GOAL_NAMES = {
    "Grabar una canción por pistas": "Record a song track by track", "Afinar mi voz": "Tune my vocals",
    "Hacer un ritmo de batería": "Make a drum beat", "Escribir una partitura o tablatura": "Write a score or tablature",
    "Pasar una grabación a partitura": "Turn a recording into a score", "Buscar acordes que suenen bien": "Find chords that sound good",
    "Aprender un solo más despacio": "Learn a solo more slowly", "Sacar los acordes y el tempo de una canción": "Get a song's chords and tempo",
    "Quitar la voz (karaoke)": "Remove the vocals (karaoke)", "Afinar la guitarra": "Tune the guitar",
    "Practicar con metrónomo": "Practise with a metronome", "Recortar o quitar ruido de un audio": "Trim or remove noise from audio",
    "Dejar mi mezcla lista para publicar": "Get my mix ready to release", "Pasar archivos a MP3 o FLAC": "Convert files to MP3 or FLAC",
    "Poner título y carátula a mis canciones": "Add titles and cover art to my songs", "Bajar el audio de un vídeo": "Get the audio from a video",
    "Pinchar y grabar una sesión": "DJ and record a session", "Que la música se mezcle sola (Auto DJ)": "Let the music mix itself (Auto DJ)",
    "Tocar instrumentos virtuales": "Play virtual instruments", "Descargar instrumentos gratuitos": "Download free instruments",
    "Conectar mi teclado MIDI": "Connect my MIDI keyboard", "Pasar las pistas separadas a partitura": "Turn the separated stems into a score",
    "Aprender a producir mis canciones": "Learn to produce my songs",
}

def T(key):
    return TEXT[LANG][key]

_translations = None
def tr(text):
    """Texto de la interfaz en el idioma elegido (resources/i18n/en.json, como el programa)."""
    global _translations
    if LANG == "es":
        return text
    if _translations is None:
        p = ROOT / "resources" / "i18n" / "en.json"
        _translations = json.loads(p.read_text(encoding="utf-8")) if p.exists() else {}
    return _translations.get(text, text)

_help_titles = {}
def help_title(spanish):
    """Título de un tema de la ayuda en el idioma elegido: el que ocupa el mismo lugar en los dos documentos."""
    if LANG == "es":
        return spanish
    if not _help_titles:
        es = [l[2:].strip() for l in (ROOT / "resources" / "help" / "ayuda.md").read_text(encoding="utf-8").splitlines() if l.startswith("# ")]
        en = [l[2:].strip() for l in (ROOT / "resources" / "help" / FILES["en"]["help"]).read_text(encoding="utf-8").splitlines() if l.startswith("# ")]
        if len(es) != len(en):
            sys.exit("La ayuda en inglés no tiene los mismos temas que la española.")
        _help_titles.update(zip(es, en))
    return _help_titles.get(spanish, spanish)

def is_block(title):
    return title.startswith("Bloque") or title.startswith("Block")

def set_language(lang):
    global LANG
    LANG = lang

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
        out.append({"id": m.group(1), "title": tr(m.group(2)), "subtitle": tr(m.group(3)), "description": tr(m.group(4))})
    return out

def help_sections():
    """ayuda.md → {título: [líneas]} en orden."""
    sections, current = {}, None
    for line in (ROOT / "resources" / "help" / FILES[LANG]["help"]).read_text(encoding="utf-8").splitlines():
        if line.startswith("# "):
            current = line[2:].strip()
            sections[current] = []
        elif current is not None:
            sections[current].append(line)
    return sections

def lessons():
    """aprender.md → [(título, [líneas])] en orden."""
    out = []
    for line in (ROOT / "resources" / "learn" / FILES[LANG]["learn"]).read_text(encoding="utf-8").splitlines():
        if line.startswith("# "):
            out.append((line[2:].strip(), []))
        elif out:
            out[-1][1].append(line)
    return out

def pedals():
    p = SRC / FILES[LANG]["pedals"]
    return json.loads(p.read_text(encoding="utf-8")) if p.exists() else {"pedals": [], "presets": []}

# ---------------------------------------------------------------------------------------------
# Markdown reducido de la ayuda → HTML
def inline(text):
    t = html.escape(text, quote=False)
    t = re.sub(r"`([^`]+)`", r"<code>\1</code>", t)
    t = re.sub(r"\*\*(.+?)\*\*", r"<strong>\1</strong>", t)
    t = re.sub(r"(?<![\w*])\*(?!\s)(.+?)(?<!\s)\*(?![\w*])", r"<em>\1</em>", t)
    keys = ("Ctrl|Alt|Mayús|Supr|Esc|Espacio|F1|Re Pág|Av Pág" if LANG == "es"
            else "Ctrl|Alt|Shift|Del|Esc|Space|F1|Page Up|Page Down")
    t = re.sub(r"\b(" + keys + r")\b(?![^<]*</strong>)", r"<kbd>\1</kbd>", t)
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
    # Las capturas, en el idioma elegido (si falta alguna, la española)
    folders = [FILES[LANG]["shots"], "capturas"] if kind == "capturas" else [kind]
    for folder in folders:
        for ext in (".png", ".jpg", ".jpeg"):
            p = SRC / folder / (tool_id + ext)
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
    "converter": ["Conversor"], "devices": ["Dispositivos"], "audio": ["Ajustes"],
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
    ("Pasar las pistas separadas a partitura", "separator"),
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
    first = help_title("Primeros pasos")
    intro = helps.get(first, [])
    chapters.append('<section class="chapter" id="primeros-pasos" data-title="' + html.escape(first) + '">\n'
                    '<div class="chapter-head"><div class="badge">1</div><div><h2>' + html.escape(first) + '</h2>'
                    '<p class="sub">' + T("first_steps_sub") + '</p></div></div>\n<div class="prose">'
                    + md_to_html(intro, collapsible=True) + '</div></section>')
    search_index.append({"id": "primeros-pasos", "t": first, "x": plain(intro)})

    for gid, gname, ids in GROUPS:
        gname = GROUP_NAMES[LANG].get(gid, gname)
        help_for = {k: [help_title(n) for n in v] for k, v in HELP_FOR.items()}
        items = []
        for tid in ids:
            t = by_id.get(tid)
            if t is None:
                continue
            body, texts = [], []
            for name in help_for.get(tid, []):
                lines = helps.get(name)
                if lines is None:
                    continue
                texts.append(plain(lines))
                if name != t["title"] and len(help_for[tid]) > 1 and name != help_for[tid][0]:
                    body.append(f'<h3 class="part">{html.escape(name)}</h3>')
                body.append(md_to_html(lines, sub_level=4, collapsible=True))
            icon = image("iconos", tid)
            shot = image("capturas", tid, 1500)
            sid = slug(t["title"])
            title = html.escape(t["title"])
            icon_html = '<img class="icon" src="' + icon + '" alt="">' if icon else '<div class="badge">&#9835;</div>'
            shot_html = ('<figure class="shot"><img src="' + shot + '" alt="' + T("page") + title + '" loading="lazy"><figcaption>'
                         + title + T("zoom") + '</figcaption></figure>') if shot else ""
            chapters.append('<section class="chapter" id="' + sid + '" data-title="' + title + '" data-group="' + gid + '">\n'
                            + '<div class="chapter-head">' + icon_html + '<div><h2>' + title + '</h2><p class="sub">'
                            + html.escape(t["subtitle"]) + '</p></div></div>\n<p class="lead">' + html.escape(t["description"]) + '</p>\n'
                            + shot_html + '\n<div class="prose">' + "".join(body) + '</div></section>')
            search_index.append({"id": sid, "t": t["title"], "x": t["subtitle"] + " " + t["description"] + " " + " ".join(texts)})
            items.append((sid, t["title"], icon))
        if gid == "empezar":
            items.insert(0, ("primeros-pasos", first, None))
        nav.append((gname, items))

    # Qué puedes hacer, pedales y el curso
    help_owner = {}
    for tid, names in HELP_FOR.items():
        for n in names:
            help_owner.setdefault(help_title(n), tid)
    extra_items = []
    pos = SRC / FILES[LANG]["ideas"]
    if pos.exists():
        lines = pos.read_text(encoding="utf-8").splitlines()
        chapters.append('<section class="chapter" id="posibilidades" data-title="' + T("ideas") + '">\n<div class="chapter-head"><div class="badge">&#9733;</div>'
                        '<div><h2>' + T("ideas") + '</h2><p class="sub">' + T("ideas_sub") + '</p></div></div>\n<div class="prose">'
                        + md_to_html(lines, collapsible=True) + '</div></section>')
        search_index.append({"id": "posibilidades", "t": T("ideas"), "x": plain(lines)})
        extra_items.append(("posibilidades", T("ideas"), None))
    pdata = pedals()
    if pdata["pedals"]:
        chapters.append('<section class="chapter" id="pedales" data-title="' + T("pedals") + '">\n<div class="chapter-head">'
                        + ('<img class="icon" src="' + image("iconos", "studio") + '" alt="">' if image("iconos", "studio") else '<div class="badge">FX</div>')
                        + '<div><h2>' + T("pedals") + '</h2><p class="sub">' + T("pedals_sub") + '</p></div></div>\n<div class="prose wide">'
                        + pedals_html(pdata) + '</div></section>')
        search_index.append({"id": "pedales", "t": T("pedals"),
                             "x": " ".join(p["name"] + " " + p["help"] + " " + " ".join(q["name"] + " " + q.get("help", "") for q in p["params"]) for p in pdata["pedals"])
                                  + " " + " ".join(pr["name"] + " " + pr.get("description", "") for pr in pdata["presets"])})
        extra_items.append(("pedales", T("pedals"), None))
    course, course_text = course_html(lessons(), by_id, help_owner)
    learn_tool = by_id.get("learn")
    chapters.append('<section class="chapter" id="curso" data-title="' + T("course") + '">\n<div class="chapter-head">'
                    + ('<img class="icon" src="' + image("iconos", "learn") + '" alt="">' if image("iconos", "learn") else '<div class="badge">&#9835;</div>')
                    + '<div><h2>' + T("course") + '</h2><p class="sub">' + html.escape(T("course_sub")) + '</p></div></div>\n'
                    + '<p class="lead">' + (html.escape(learn_tool["description"]) if learn_tool else "") + T("course_lead") + '</p>'
                    + '<div class="prose">' + course + '</div></section>')
    search_index.append({"id": "curso", "t": T("course"), "x": course_text})
    extra_items.append(("curso", T("course"), None))
    nav.append((T("deeper"), extra_items))

    # Referencia
    ref_items = []
    for rid, name in EXTRA:
        name = help_title(name)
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
    nav.append((T("reference"), ref_items))

    nav_html = []
    for gname, items in nav:
        nav_html.append(f'<div class="nav-group"><div class="nav-title">{html.escape(gname)}</div>')
        for sid, title, icon in items:
            ic = '<img src="' + icon + '" alt="">' if icon else '<span class="dot"></span>'
            nav_html.append('<a href="#' + sid + '" data-target="' + sid + '">' + ic + '<span>' + html.escape(title) + '</span></a>')
        nav_html.append("</div>")

    goals_html = "".join(
        '<button class="goal" data-go="' + slug(by_id[g[1]]["title"]) + '">' + html.escape(g[0] if LANG == "es" else GOAL_NAMES.get(g[0], g[0])) + '<span>'
        + html.escape(by_id[g[1]]["title"]) + ' &#8594;</span></button>'
        for g in GOALS if g[1] in by_id)

    card_list = []
    for t in tl:
        ic = image("iconos", t["id"])
        img = '<img src="' + ic + '" alt="">' if ic else ""
        card_list.append('<a class="card" href="#' + slug(t["title"]) + '">' + img + "<strong>" + html.escape(t["title"])
                         + "</strong><span>" + html.escape(t["subtitle"]) + "</span></a>")
    cards = "".join(card_list)

    template = (SRC / FILES[LANG]["manual_tpl"]).read_text(encoding="utf-8")
    page = (template.replace("{{FONTS}}", fonts_css()).replace("{{VERSION}}", ver)
            .replace("{{NAV}}", "\n".join(nav_html)).replace("{{GOALS}}", goals_html).replace("{{CARDS}}", cards)
            .replace("{{HERO}}", '<img class="hero-shot" src="' + hero_shot + '" alt="AudioMasterTool">' if hero_shot else "")
            .replace("{{CHAPTERS}}", "\n".join(chapters))
            .replace("{{INDEX}}", json.dumps(search_index, ensure_ascii=False))
            .replace("{{NUM_TOOLS}}", str(len(tl))))
    OUT.mkdir(exist_ok=True)
    (OUT / FILES[LANG]["manual"]).write_text(page, encoding="utf-8")
    return OUT / FILES[LANG]["manual"]

def number(v):
    s = ("%.2f" % v).rstrip("0").rstrip(".")
    return (s.replace(".", ",") if LANG == "es" else s).replace("-", "−")

def param_value(prm, v):
    if prm.get("choices"):
        i = int(round(v))
        return prm["choices"][i] if 0 <= i < len(prm["choices"]) else str(i)
    if prm.get("toggle"):
        return T("on") if v >= 0.5 else T("off")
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
    out = ['<p class="lead">' + str(len(data["pedals"])) + T("pedals_lead") + '</p>',
           '<div class="tip">' + T("pedals_tip") + '</div>']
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
                    rng = " · ".join(prm["choices"]) if len(prm["choices"]) <= 4 else str(len(prm["choices"])) + T("options")
                elif prm.get("toggle"):
                    rng = T("yes_no")
                else:
                    rng = param_value(prm, prm["min"]) + T("to") + param_value(prm, prm["max"])
                rows.append("<tr><td><b>" + html.escape(prm["name"]) + "</b></td><td>" + html.escape(rng) + "</td><td>"
                            + html.escape(param_value(prm, prm["default"])) + "</td><td>" + html.escape(what) + "</td></tr>")
            out.append('<div class="pedal" id="pedal-' + p["id"] + '"><div class="pedal-head"><span class="swatch" style="background:' + colour + '"></span><h4>'
                       + html.escape(p["name"]) + '</h4></div><p>' + html.escape(help_text) + '</p>'
                       + '<table class="knobs"><thead><tr><th>' + T("knob") + '</th><th>' + T("range") + '</th><th>' + T("default") + '</th><th>' + T("what") + '</th></tr></thead><tbody>'
                       + "".join(rows) + '</tbody></table></div>')
        out.append('</div>')
    presets = data["presets"]
    if presets:
        out.append('<h3 class="part">' + T("factory") + str(len(presets)) + ')</h3><p>' + T("factory_lead") + '</p>')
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
        section = is_block(title)
        practices, body = [], []
        for l in lines:
            m = re.match(r"^>\s*([^|]+)\|\s*(.+)$", l)
            if m:
                practices.append((m.group(1).strip(), m.group(2).strip()))
            else:
                body.append(l)
        while body and (not body[-1].strip() or body[-1].strip() in ("## Practica", "## Practice")):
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
                    label = T("help_label") + topic
                elif target == "home":
                    link, label = '#primeros-pasos', T("home")
                else:
                    tool = by_id.get(target)
                    link = '#' + slug(tool["title"]) if tool else '#'
                    label = tool["title"] if tool else target
                items.append('<li><span>' + inline(text) + '</span><a href="' + link + '">' + html.escape(label) + ' &#8594;</a></li>')
            prac_html = '<div class="practice"><div class="practice-title">' + T("practice") + '</div><ul>' + "".join(items) + '</ul></div>'
        if section:
            out.append('<h3 class="part">' + html.escape(title) + '</h3>' + md_to_html(body, sub_level=4))
        else:
            # «Para saber más»: plegado, como en la página Aprender
            cut = next((i for i, l in enumerate(body) if l.strip() in ("## Para saber más", "## Going deeper")), None)
            main_html = md_to_html(body if cut is None else body[:cut], sub_level=5)
            deep_html = ""
            if cut is not None:
                deep_html = ('<details class="sub deeper"><summary><h5>' + html.escape(body[cut].strip()[3:]) + '</h5></summary><div class="sub-body">'
                             + md_to_html(body[cut + 1:], sub_level=6) + '</div></details>')
            out.append('<details class="sub lesson"><summary><h4>' + html.escape(title) + '</h4></summary><div class="sub-body">'
                       + main_html + deep_html + prac_html + '</div></details>')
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
                m = re.match(r"(.*?\*\*[^*]+\*\*(?:\s*(?:/|y|o|and|or|–)\s*\*\*[^*]+\*\*)*)\s+(.*)", part.strip())
                keys, what = (m.group(1), m.group(2)) if m else (part, "")
                rows.append(f'<tr><td class="area">{html.escape(area)}</td><td class="keys">{inline(keys)}</td><td>{inline(what)}</td></tr>')
    return ('<input class="filter" id="shortcutFilter" type="search" placeholder="' + html.escape(T("filter")) + '">'
            '<table class="shortcuts" id="shortcuts"><thead><tr><th>' + T("where") + '</th><th>' + T("key") + '</th><th>' + T("what") + '</th></tr></thead><tbody>'
            + "".join(rows) + "</tbody></table>")

# ---------------------------------------------------------------------------------------------
def build_brochure(ver, tl):
    by_id = {t["id"]: t for t in tl}
    def shot(tid, w=1400):
        # La portada lleva la captura entera (con la barra lateral); el resto, solo la página
        return image("capturas", tid, w, crop_sidebar=(tid != "home")) or ""
    def icon(tid):
        return image("iconos", tid) or ""
    template = (SRC / FILES[LANG]["brochure_tpl"]).read_text(encoding="utf-8")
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
    # Los apartados de un solo pedal, al final: así las tres columnas del folleto se reparten mejor
    cats.sort(key=lambda c: sum(1 for p in pdata["pedals"] if p["category"] == c) == 1)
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
        if is_block(title):
            current = {"title": title.split("·", 1)[-1].strip(),
                       "num": title.split("·")[0].replace("Bloque", "").replace("Block", "").strip(), "lessons": []}
            course.append(current)
        elif current is not None:
            current["lessons"].append(re.sub(r"^[0-9.]+\s*·\s*", "", title))
            n_lessons += 1
    page = page.replace("{{COURSE}}", "".join('<div class="cblock"><div class="n">' + html.escape(c["num"]) + '</div><div><strong>' + html.escape(c["title"]) + '</strong><span>'
                                              + html.escape(" · ".join(c["lessons"])) + '</span></div></div>' for c in course))
    page = page.replace("{{NUM_LESSONS}}", str(n_lessons))
    counter = iter(range(2, 100))   # la portada no lleva número
    page = re.sub(r"\{\{PAGE\}\}", lambda m: str(next(counter)), page)
    tmp = SRC / ("_folleto-" + LANG + ".html")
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

def build(lang):
    set_language(lang)
    ver, tl, helps = version(), tools(), help_sections()
    missing = [t["id"] for t in tl if t["id"] not in HELP_FOR]
    if missing:
        print("Aviso: herramientas sin tema de ayuda asignado:", ", ".join(missing))
    if lang != "es" and not (SRC / FILES[lang]["pedals"]).exists():
        print("Aviso: falta", FILES[lang]["pedals"], "(AudioMasterTool --lang", lang, "--export-pedals ...): el manual sale sin pedales.")
    manual = build_manual(ver, tl, helps)
    print("Manual:", manual, f"({manual.stat().st_size // 1024} KB)")
    if "--sin-pdf" not in sys.argv:
        brochure = build_brochure(ver, tl)
        pdf = OUT / FILES[lang]["brochure"]
        if print_pdf(brochure, pdf):
            print("Folleto:", pdf, f"({pdf.stat().st_size // 1024} KB)")
        if "--conservar-html" not in sys.argv:
            brochure.unlink(missing_ok=True)

def main():
    langs = list(FILES)
    if "--idioma" in sys.argv:
        i = sys.argv.index("--idioma")
        if i + 1 >= len(sys.argv) or sys.argv[i + 1] not in FILES:
            sys.exit("Después de --idioma va es o en.")
        langs = [sys.argv[i + 1]]
    for lang in langs:
        build(lang)

if __name__ == "__main__":
    main()
