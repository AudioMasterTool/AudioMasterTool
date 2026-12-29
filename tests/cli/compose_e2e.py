#!/usr/bin/env python3
"""Prueba de principio a fin de las herramientas de composición del servidor MCP (solo biblioteca estándar).

Uso: python compose_e2e.py <ruta de AudioMasterToolCLI> [library.xml]
Compone una canción corta (acordes, bajo, batería y melodía), monta la estructura, mezcla, la exporta
y comprueba con analyze_audio que el tempo y la tonalidad son los escritos. Crea una carpeta temporal
y la borra al acabar. Sale con 1 si algo falla.
"""
import array, collections, json, math, os, queue, re, shutil, struct, subprocess, sys, tempfile, threading, time

if len(sys.argv) not in (2, 3):
    sys.exit(__doc__)
C = sys.argv[1]
library = sys.argv[2] if len(sys.argv) == 3 else None
root = tempfile.mkdtemp(prefix="amt-compose-")
allowed = os.path.join(root, "permitida"); outside = os.path.join(root, "fuera")
os.makedirs(allowed); os.makedirs(outside)
PROJECT = os.path.join(allowed, "Canción de prueba")

args = [C, "--lang", "es", "--mcp", "--allow", allowed]   # mensajes en español
if library:
    args += ["--library", library]
else:
    # Biblioteca vacía: la prueba no depende de lo que haya instalado en el equipo
    empty = os.path.join(root, "library.xml")
    open(empty, "w").write('<?xml version="1.0"?><AMTLIBRARY version="1"><SAMPLES/></AMTLIBRARY>')
    args += ["--library", empty]
# Igual con la voz: una carpeta vacía (sin instalar), o la que se diga
VOICE = os.environ.get("AMT_VOICE")
no_voice = os.path.join(root, "sin-voz"); os.makedirs(no_voice)
args += ["--voice", VOICE or no_voice]
# Y con la música con IA: el motor de mentira que se compila con las pruebas (AMT_FAKE_MUSIC), o nada instalado
FAKE_MUSIC = os.environ.get("AMT_FAKE_MUSIC")
music = os.path.join(root, "musica"); os.makedirs(os.path.join(music, "motor")); os.makedirs(os.path.join(music, "ace-step-turbo"))
if FAKE_MUSIC:
    shutil.copy(FAKE_MUSIC, os.path.join(music, "motor", "audiocpp_cli" + (".exe" if os.name == "nt" else "")))
    open(os.path.join(music, "ace-step-turbo", "ace-step-1.5-turbo-q8_0.gguf"), "w").write("modelo")
args += ["--music-ai", music]
p = subprocess.Popen(args, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL)
q = queue.Queue()
threading.Thread(target=lambda: [q.put(l) for l in p.stdout], daemon=True).start()
fails = 0
next_id = [100]

def check(c, msg):
    global fails
    print(("ok  " if c else "FALLO ") + msg)
    if not c:
        fails += 1

def send(m):
    p.stdin.write((json.dumps(m) + "\n").encode()); p.stdin.flush()

def recv(timeout=120):
    return json.loads(q.get(timeout=timeout).decode())

def call(name, arguments, timeout=300):
    next_id[0] += 1
    send({"jsonrpc": "2.0", "id": next_id[0], "method": "tools/call", "params": {"name": name, "arguments": arguments}})
    while True:
        r = recv(timeout)
        if r.get("id") == next_id[0]:
            res = r["result"]
            return res["isError"], res.get("structuredContent", {}), res["content"][0]["text"]

def render(tool, arguments):
    """Exporta en segundo plano y espera el resultado, como haría una IA."""
    err, sc, txt = call(tool, arguments)
    if err:
        return err, sc, txt
    job = sc["job"]
    while sc["state"] in ("queued", "running"):
        err, sc, txt = call("render_status", {"job": job, "wait_s": 5})
        if err:
            return err, sc, txt
    return sc["state"] != "done", sc.get("result", {}), sc.get("error", txt)

send({"jsonrpc": "2.0", "id": 1, "method": "initialize", "params": {"protocolVersion": "2025-06-18", "capabilities": {}, "clientInfo": {"name": "t", "version": "1"}}})
r = recv(); check("create_project" in r["result"]["instructions"], "las instrucciones explican cómo componer")
send({"jsonrpc": "2.0", "method": "notifications/initialized"})
send({"jsonrpc": "2.0", "id": 2, "method": "tools/list"})
r = recv(); names = [t["name"] for t in r["result"]["tools"]]
check(len(names) == 49 and "write_chords" in names and "render_mix" in names, "tools/list: %d herramientas" % len(names))
for t in r["result"]["tools"]:
    s = t["inputSchema"]
    assert s["type"] == "object" and s["additionalProperties"] is False, t["name"]

# --- Catálogos
err, sc, txt = call("list_instruments", {})
check(not err and len(sc["builtin"]) == 3, "list_instruments: " + txt)
err, sc, txt = call("list_effects", {})
check(not err and len(sc["pedals"]) >= 20 and len(sc["presets"]) >= 40, "list_effects: " + txt)
master_presets = [x["name"] for x in sc["presets"] if x["category"] in ("Máster", "Master")]
keys_presets = [x["name"] for x in sc["presets"] if x["category"] == "Teclados"]
err, sc, txt = call("list_styles", {})
check(not err and any(x["name"] == "Pop" for x in sc["drum_rhythms"]) and len(sc["chord_styles"]) == 8, "list_styles: " + txt)

# --- Proyecto
err, sc, txt = call("create_project", {"project": PROJECT, "tempo": 96, "beats_per_bar": 4, "title": "Prueba", "artist": "AMT", "key": "Am"})
check(not err and os.path.isfile(os.path.join(PROJECT, "project.xml")), "create_project: " + txt)
err, sc, txt = call("create_project", {"project": PROJECT})
check(err, "no crea encima de una carpeta que existe")
err, sc, txt = call("create_project", {"project": os.path.join(outside, "x")})
check(err and "permitidas" in txt, "no crea fuera de las carpetas permitidas")
check(err and allowed in txt, "el error dice cuál es la carpeta permitida")
err, sc, txt = call("get_project", {"project": PROJECT})
check(not err and sc["tracks"] == [] and sc["tempo"] == 96 and sc["song"]["key"] == "Am", "proyecto nuevo sin pistas")

tracks = {}
for name, kind in (("Piano", "midi"), ("Bajo", "midi"), ("Batería", "drums"), ("Melodía", "midi"), ("Voz", "audio")):
    err, sc, txt = call("add_track", {"project": PROJECT, "name": name, "type": kind})
    check(not err and sc["type"] == kind, "add_track %s: %s" % (name, txt))
    tracks[name] = sc.get("track")
check(tracks == {"Piano": 1, "Bajo": 2, "Batería": 3, "Melodía": 4, "Voz": 5}, "números de pista")
err, sc, txt = call("add_track", {"project": PROJECT, "name": "X", "type": "audio", "instrument": {"source": "builtin"}})
check(err, "una pista de audio no lleva instrumento")
err, sc, txt = call("add_track", {"project": PROJECT, "name": "X", "instrument": {"source": "library", "name": "GeneralUser"}})
check(err and ("biblioteca" in txt), "instrumento de la biblioteca que no está: " + txt[:80])

# --- Partes (8 compases)
err, sc, txt = call("write_chords", {"project": PROJECT, "track": "Piano", "progression": "Am F C G", "repeat": 2, "style": "ballad", "humanize": 0.3})
check(not err and sc["bars"] == 8 and sc["chords"][0].startswith("Am (i)") and "G (VII)" in sc["chords"][3], "write_chords: %s %s" % (txt, sc.get("chords")))
err, sc, txt = call("write_bass", {"project": PROJECT, "track": 2, "progression": "Am F C G", "repeat": 2, "style": "root_fifth"})
check(not err and sc["notes_written"] == 16, "write_bass: " + txt)
err, sc, txt = call("write_drums", {"project": PROJECT, "track": 3, "rhythm": "Pop", "bars": 8, "fill": True, "crash": True})
check(not err and sc["bars"] == 8, "write_drums: " + txt)
err, sc, txt = call("write_drums", {"project": PROJECT, "track": 3, "rhythm": "Vals 3/4"})
check(err and "pulsos" in txt, "ritmo de otro compás rechazado")
err, sc, txt = call("write_drums", {"project": PROJECT, "track": 3, "pattern": {"kick": "x...x...", "snare": "....x......."}})
check(err, "patrón con líneas desiguales rechazado")
melody = [{"pitch": "E5", "start": 0, "length": 1.5}, {"pitch": "D5", "start": 1.5, "length": 0.5}, {"pitch": "C5", "start": 2, "length": 2},
          {"pitch": 72, "start": 4, "length": 1, "velocity": 80}, {"pitch": "A4", "start": 5, "length": 3}]
err, sc, txt = call("write_notes", {"project": PROJECT, "track": "Melodía", "bar": 1, "notes": melody})
check(not err and sc["notes_written"] == 5 and sc["bars"] == 2, "write_notes: " + txt)
err, sc, txt = call("write_notes", {"project": PROJECT, "track": "Voz", "notes": melody})
check(err and "MIDI" in txt, "no escribe notas en una pista de audio")
err, sc, txt = call("write_notes", {"project": PROJECT, "track": 4, "notes": [{"pitch": "H9", "start": 0, "length": 1}]})
check(err and "pitch" in txt, "nota mal escrita rechazada")
err, sc, txt = call("read_notes", {"project": PROJECT, "track": 4})
got = [(n["bar"], n["beat"], n["name"], n["length"]) for n in sc.get("notes", [])]
check(got == [(1, 1, "E5", 1.5), (1, 2.5, "D5", 0.5), (1, 3, "C5", 2), (2, 1, "C5", 1), (2, 2, "A4", 3)], "read_notes devuelve lo escrito: %s" % got)
# merge: añade una nota sin borrar las demás
err, sc, txt = call("write_notes", {"project": PROJECT, "track": 4, "bar": 2, "beat": 4, "notes": [{"pitch": "B4", "start": 0, "length": 1}], "mode": "merge", "length_beats": 1})
err, sc, txt = call("read_notes", {"project": PROJECT, "track": 4})
check(len(sc.get("notes", [])) == 6, "merge conserva lo que había (%d notas)" % len(sc.get("notes", [])))

# --- Estructura: los 8 compases otra vez
err, sc, txt = call("copy_bars", {"project": PROJECT, "from_bar": 1, "bars": 8, "to_bar": 9})
check(not err, "copy_bars: " + txt)
err, sc, txt = call("copy_bars", {"project": PROJECT, "from_bar": 1, "bars": 8, "to_bar": 5})
check(err, "copy_bars rechaza destino solapado")
err, sc, txt = call("read_notes", {"project": PROJECT, "track": 4, "from_bar": 9, "bars": 2})
check([n["name"] for n in sc.get("notes", [])][:3] == ["E5", "D5", "C5"], "la melodía también está en el compás 9")
err, sc, txt = call("clear_bars", {"project": PROJECT, "from_bar": 15, "bars": 2, "tracks": ["Melodía"]})
check(not err, "clear_bars: " + txt)

# --- Mezcla
err, sc, txt = call("set_track", {"project": PROJECT, "track": "Bajo", "volume_db": -3, "pan": -0.1})
check(not err and abs(sc["volume_db"] + 3) < 0.11, "set_track volumen: " + txt)
if keys_presets:
    err, sc, txt = call("set_track", {"project": PROJECT, "track": "Piano", "effects_preset": keys_presets[0]})
    check(not err and len(sc["effects"]) > 0, "preset de teclados: " + txt)
err, sc, txt = call("set_track", {"project": PROJECT, "track": "Melodía", "effects": [{"id": "reverb", "params": {"mix": 0.25}}]})
check(not err or "no tiene el mando" in txt, "cadena propia: " + txt)
err, sc, txt = call("set_track", {"project": PROJECT, "track": "Melodía", "effects": [{"id": "nopedal"}]})
check(err, "pedal que no existe rechazado")
err, sc, txt = call("set_track", {"project": PROJECT, "track": "Melodía", "effects": [{"id": "compressor", "params": {"threshold": 999}}]})
check(err, "valor fuera de rango rechazado: " + txt[:90])
SC = {"id": "sidechain", "params": {"threshold": -40}, "sidechain_track": "Batería"}
err, sc, txt = call("set_track", {"project": PROJECT, "track": "Bajo", "effects": [SC]})
check(not err and sc["effects"][0]["sidechain_track"] == 3, "el bajo baja con la batería (sidechain): " + txt)
err, sc, txt = call("set_track", {"project": PROJECT, "track": "Batería", "effects": [dict(SC, sidechain_track="Bajo")]})
check(err, "sidechain en círculo rechazado: " + txt[:90])
err, sc, txt = call("set_track", {"project": PROJECT, "track": "Melodía", "effects": [{"id": "reverb", "sidechain_track": 1}]})
check(err, "sidechain_track solo en el pedal sidechain")
err, sc, txt = call("set_master", {"project": PROJECT, "effects": [SC]})
check(err, "sidechain_track no vale en el máster")
if master_presets:
    err, sc, txt = call("set_master", {"project": PROJECT, "preset": master_presets[0], "volume_db": -1})
    check(not err and len(sc["master_effects"]) > 0, "set_master: " + txt)

# --- Tempo: las notas siguen en sus compases
err, sc, txt = call("set_project", {"project": PROJECT, "tempo": 100, "lyrics": "Primera línea\nSegunda línea", "notes": "Estrofa 1-8, repetición 9-16"})
check(not err and sc["tempo"] == 100, "set_project tempo: " + txt)
err, sc, txt = call("read_notes", {"project": PROJECT, "track": 4, "bars": 2})
got = [(n["bar"], n["beat"], n["length"]) for n in sc.get("notes", [])]
check(got[:3] == [(1, 1, 1.5), (1, 2.5, 0.5), (1, 3, 2)], "tras cambiar el tempo, mismos compases y pulsos: %s" % got[:3])

# --- El programa (u otro) cambia el proyecto: la sesión lo vuelve a leer
xml_path = os.path.join(PROJECT, "project.xml")
xml = open(xml_path, encoding="utf-8").read()
open(xml_path, "w", encoding="utf-8").write(re.sub(r'master="[0-9.e-]+"', 'master="0.5"', xml, count=1))
err, sc, txt = call("get_project", {"project": PROJECT})
check(not err and abs(sc["master_volume_db"] - (-6.0)) < 0.2, "detecta el cambio hecho fuera (master %.1f dB)" % sc.get("master_volume_db", 0))
check(len(sc["tracks"]) == 5 and abs(sc["length_bars"] - 16) < 0.6, "get_project: %d pistas, %.2f compases" % (len(sc["tracks"]), sc["length_bars"]))
check(sc["song"]["lyrics"].startswith("Primera"), "la letra queda guardada")

# --- Exportar y comprobar
MIX = os.path.join(allowed, "mezcla.wav")
err, sc, txt = render("render_mix", {"project": PROJECT, "output": MIX, "normalize_lufs": -14})
seconds = 16 * 4 * 60 / 100
check(not err and os.path.isfile(MIX) and seconds <= sc["duration_s"] <= seconds + 21, "render_mix: " + txt)
check(not err and -15.5 <= sc["integrated_lufs"] <= -13.9 and sc["true_peak_dbtp"] <= -0.95,
      "sonoridad cerca de -14 LUFS (%.1f) y picos bajo -1 dBTP (%.1f)" % (sc.get("integrated_lufs", 0), sc.get("true_peak_dbtp", 0)))
err, sc2, txt = render("render_mix", {"project": PROJECT, "output": MIX})
check(not err and sc2["output"] != MIX, "no sobrescribe la mezcla anterior")
err, sc, txt = render("render_mix", {"project": PROJECT, "output": os.path.join(outside, "m.wav")})
check(err, "no exporta fuera de las carpetas permitidas")
err, sc, txt = call("analyze_audio", {"path": MIX})
bpm = sc.get("tempo", {}).get("bpm", 0)
key = sc.get("key", {}).get("name", "")
check(not err and min(abs(bpm - 100), abs(bpm - 50), abs(bpm - 200)) < 3, "el análisis encuentra el tempo escrito: %.1f" % bpm)
check(key in ("A minor", "La menor", "C major", "Do mayor", "Am", "C"), "el análisis encuentra la tonalidad escrita: " + key)
err, sc, txt = call("master_audio", {"input": MIX, "output": os.path.join(allowed, "master.wav")})
check(not err, "master_audio de la mezcla: " + txt)

# --- Regresión: a 174 BPM un pulso no cabe en un número entero de muestras
# (16551,72 a 48 kHz). Una toma escrita después de la siguiente no puede taparle el primer golpe, ni al copiarla.
# Los compases 15-16 empiezan en x,55 muestras y acaban en x,34: es justo el caso que se pasaba una muestra.
P174 = os.path.join(allowed, "Tempo 174")
err, sc, txt = call("create_project", {"project": P174, "tempo": 174})
check(not err, "create_project a 174 BPM: " + txt)
err, sc, txt = call("add_track", {"project": P174, "name": "Break", "type": "drums"})
groove = {"kick": "X.x.......Xx....", "snare": "....X.......X...", "hihat": "x.x.x.x.x.x.x.x."}
err, sc, txt = call("write_drums", {"project": P174, "track": "Break", "bar": 17, "bars": 2, "pattern": groove, "crash": True})
check(not err, "batería en los compases 17-18")
err, sc, txt = call("write_drums", {"project": P174, "track": "Break", "bar": 15, "bars": 2, "pattern": {"hihat": "x.x.x.x.x.x.x.x."}})
check(not err, "y después en los compases 15-16")
err, sc, txt = call("read_notes", {"project": P174, "track": "Break", "from_bar": 17, "bars": 1})
first = [n for n in sc.get("notes", []) if n["bar"] == 17 and abs(n["beat"] - 1.0) < 1e-6]
check(not err and {36, 49} <= {n["pitch"] for n in first}, "el primer golpe del compás 17 sigue sonando (bombo y platillo)")
check(not err and all(1.0 <= n["beat"] < 5.0 for n in sc["notes"]), "read_notes no pone golpes en el pulso 5 del compás anterior")
err, sc, txt = call("copy_bars", {"project": P174, "from_bar": 15, "bars": 4, "to_bar": 25})
err, sc, txt = call("read_notes", {"project": P174, "track": "Break", "from_bar": 27, "bars": 1})
first = [n for n in sc.get("notes", []) if n["bar"] == 27 and abs(n["beat"] - 1.0) < 1e-6]
check(not err and {36, 49} <= {n["pitch"] for n in first}, "copy_bars conserva el primer golpe del compás copiado")
# Mezcla ya limitada en el máster: normalize_lufs tiene que llegar a la sonoridad pedida
err, sc, txt = call("set_master", {"project": P174, "preset": "Máster con pegada" if "Máster con pegada" in master_presets else master_presets[0]})
err, sc, txt = render("render_mix", {"project": P174, "output": os.path.join(allowed, "174.wav"), "normalize_lufs": -10})
check(not err and abs(sc["integrated_lufs"] - (-10)) <= 0.6 and sc["true_peak_dbtp"] <= -0.95 and "limiter_max_reduction_db" in sc,
      "normalize_lufs llega a -10 LUFS con la mezcla limitada (%.1f LUFS, %.1f dBTP)" % (sc.get("integrated_lufs", 0), sc.get("true_peak_dbtp", 0)))

# --- Importar audio en la pista de voz
err, sc, txt = call("import_audio", {"project": PROJECT, "path": MIX, "track": "Voz", "bar": 1})
check(not err and sc["track"] == 5, "import_audio: " + txt)
err, sc, txt = call("set_project", {"project": PROJECT, "tempo": 90})
check(err and "audio" in txt, "no cambia el tempo con audio importado")
err, sc, txt = call("remove_track", {"project": PROJECT, "track": "Voz"})
check(not err, "remove_track: " + txt)

# --- Buses, automatización y cambios de tempo
PM = os.path.join(allowed, "mesa")
call("create_project", {"project": PM, "tempo": 120})
call("add_track", {"project": PM, "name": "Piano"})
call("add_track", {"project": PM, "name": "Batería", "type": "drums"})
err, sc, txt = call("add_track", {"project": PM, "name": "Reverb", "type": "bus"})
check(not err and sc["type"] == "bus", "add_track bus: " + txt)
err, sc, txt = call("add_track", {"project": PM, "name": "Grupo", "type": "bus", "instrument": {"source": "builtin"}})
check(err, "un bus no lleva instrumento")
call("add_track", {"project": PM, "name": "Grupo", "type": "bus"})
call("set_track", {"project": PM, "track": "Reverb", "effects": [{"id": "reverb"}]})
call("write_chords", {"project": PM, "track": "Piano", "progression": "Am F C G"})
call("write_drums", {"project": PM, "track": "Batería", "pattern": {"kick": "x...x...x...x..."}, "bars": 4})
err, sc, txt = call("set_track", {"project": PM, "track": "Piano", "output": "Grupo", "sends": [{"bus": "Reverb", "level_db": -9}],
                                  "effects": [{"id": "treble"}],
                                  "automation": [{"control": "volume", "points": [{"bar": 1, "value": -20}, {"bar": 3, "beat": 1, "value": 0}]},
                                                 {"control": "send", "bus": "Reverb", "points": [{"bar": 2, "value": -60}, {"bar": 4, "value": 0}]},
                                                 {"control": "pan", "points": [{"bar": 1, "value": -0.5}]}]})
check(not err and sc["output"] == "Grupo" and sc["sends"][0]["bus"] == "Reverb" and len(sc["automation"]) == 3, "salida, envío y curvas: " + txt)
vol = [a for a in sc.get("automation", []) if a["control"] == "volume"][0]["points"]
check([(q["bar"], q["beat"], q["value"]) for q in vol] == [(1, 1, -20), (3, 1, 0)], "la curva vuelve como se escribió: %s" % vol)
err, sc, txt = call("list_effects", {})
param = [e for e in sc["pedals"] if e["id"] == "treble"][0]["params"]
param = [q for q in param if q.get("max", 0) >= 5000][0]["id"]
err, sc, txt = call("set_track", {"project": PM, "track": "Piano", "automation": [{"control": "pedal", "effect": 1, "param": param, "points": [{"bar": 1, "value": 5000}]}]})
check(not err and any(a["control"] == "pedal" and a["param"] == param for a in sc["automation"]), "curva de un pedal: " + txt)
err, sc, txt = call("set_track", {"project": PM, "track": "Piano", "name": "Otro", "automation": [{"control": "pedal", "effect": 7, "param": "x", "points": []}]})
check(err, "pedal que no existe: " + txt[:90])
err, sc, txt = call("get_project", {"project": PM})
check(sc["tracks"][0]["name"] == "Piano", "un cambio rechazado no se queda a medias")
err, sc, txt = call("set_track", {"project": PM, "track": "Reverb", "output": "Reverb"})
check(err, "un bus no sale por sí mismo")
err, sc, txt = call("set_track", {"project": PM, "track": "Piano", "output": "Batería"})
check(err, "la salida tiene que ser un bus")
# Carpetas y VCA (en otra canción: meter una pista en una carpeta cambia los números)
PF = os.path.join(allowed, "carpetas")
call("create_project", {"project": PF, "tempo": 120})
for name in ("Bajo", "Teclas"):
    call("add_track", {"project": PF, "name": name})
err, sc, txt = call("add_track", {"project": PF, "name": "Ritmo", "type": "folder"})
check(not err and sc["type"] == "folder" and sc["volume_db"] == 0, "add_track folder: " + txt)
call("add_track", {"project": PF, "name": "Mando", "type": "vca"})
err, sc, txt = call("set_track", {"project": PF, "track": "Bajo", "folder": "Ritmo", "vca": "Mando"})
check(not err and sc["folder"] == "Ritmo" and sc["vca"] == "Mando" and sc["track"] == 3, "carpeta y VCA: " + txt)
err, sc, txt = call("set_track", {"project": PF, "track": "Ritmo", "folder": "Ritmo"})
check(err, "una carpeta no va dentro de sí misma")
err, sc, txt = call("set_track", {"project": PF, "track": "Mando", "effects": [{"id": "reverb"}]})
check(err, "un VCA no lleva efectos: " + txt)
err, sc, txt = call("set_track", {"project": PF, "track": "Bajo", "folder": "none"})
check(not err and "folder" not in sc, "sacar de la carpeta: " + txt)

err, sc, txt = call("set_master", {"project": PM, "automation": [{"control": "volume", "points": [{"bar": 3, "value": 0}, {"bar": 5, "value": -60}]}]})
check(not err and sc["automation"][0]["control"] == "volume", "fundido final en el máster: " + txt)

err, sc, txt = call("set_project", {"project": PM, "tempo_changes": [{"bar": 3, "tempo": 60}, {"bar": 5, "tempo": 90, "beats_per_bar": 3}]})
check(not err and sc["tempo_changes"] == [{"bar": 3, "tempo": 60, "beats_per_bar": 4}, {"bar": 5, "tempo": 90, "beats_per_bar": 3}], "cambios de tempo: " + txt)
err, sc, txt = call("get_project", {"project": PM})
check(abs(sc["length_seconds"] - 12.0) < 0.01 and abs(sc["length_bars"] - 4) < 0.01, "2 compases a 120 y 2 a 60: %s s, %s compases" % (sc["length_seconds"], sc["length_bars"]))
err, sc, txt = call("read_notes", {"project": PM, "track": "Batería"})
check([(n["bar"], n["beat"]) for n in sc["notes"]] == [(b, float(k)) for b in range(1, 5) for k in range(1, 5)], "los golpes siguen en su pulso")
err, sc, txt = call("copy_bars", {"project": PM, "from_bar": 1, "bars": 1, "to_bar": 4, "tracks": ["Batería"]})
err2, sc2, txt2 = call("read_notes", {"project": PM, "track": "Batería", "from_bar": 4, "bars": 1})
check(not err and [n["beat"] for n in sc2["notes"]] == [1, 2, 3, 4], "copiar a otro tempo reescribe las notas en su pulso: " + txt)
err, sc, txt = call("copy_bars", {"project": PM, "from_bar": 1, "bars": 1, "to_bar": 5})
check(err, "copiar de 4/4 a 3/4 se rechaza: " + txt[:90])
err, sc, txt = call("write_chords", {"project": PM, "track": "Piano", "progression": "Am F", "bar": 4})
check(err and "5" in txt, "acordes que cruzan un cambio de compás: " + txt[:110])
err, sc, txt = call("write_chords", {"project": PM, "track": "Piano", "progression": "Am F", "bar": 5})
check(not err and sc["from_bar"] == 5 and sc["bars"] == 2, "acordes en 3/4: " + txt)
err, sc, txt = call("read_notes", {"project": PM, "track": "Piano", "from_bar": 6, "bars": 1})
check(not err and sc["notes"] and all(n["bar"] == 6 and n["beat"] == 1 and n["length"] <= 3.001 for n in sc["notes"]), "el segundo acorde empieza en el compás 6")
err, sc, txt = call("set_project", {"project": PM, "tempo_changes": []})
err2, sc2, txt2 = call("get_project", {"project": PM})
check(not err and "tempo_changes" not in sc2, "quitar los cambios de tempo")
out = os.path.join(allowed, "mesa.wav")
err, sc, txt = render("render_mix", {"project": PM, "output": out})
check(not err and sc["duration_s"] > 5, "mezcla con buses y automatización: " + txt)


def wav(path):
    """Un canal por lista (WAV de 24 bits o de 32 en coma flotante)."""
    data = open(path, "rb").read()
    at, fmt, body = 12, None, None
    while at + 8 <= len(data):
        name, size = data[at:at + 4], struct.unpack("<I", data[at + 4:at + 8])[0]
        if name == b"fmt ":
            fmt = struct.unpack("<HHIIHH", data[at + 8:at + 24])
        if name == b"data":
            body = data[at + 8:at + 8 + size]
        at += 8 + size + (size & 1)
    channels, rate, bits = fmt[1], fmt[2], fmt[5]
    if bits == 32:
        samples = array.array("f"); samples.frombytes(body[:len(body) // 4 * 4])
    else:
        padded = bytearray(len(body) // 3 * 4)
        for k in range(3):
            padded[k + 1::4] = body[k:len(body) // 3 * 3:3]
        whole = array.array("i"); whole.frombytes(bytes(padded))
        samples = [x / 2147483648.0 for x in whole]
    return [samples[c::channels] for c in range(channels)], rate

def level(channel, rate, second, window=0.1):
    part = channel[int((second - window / 2) * rate):int((second + window / 2) * rate)]
    return 10 * math.log10(max(1e-20, sum(x * x for x in part) / max(1, len(part))))

# --- Automatización por compases
PA = os.path.join(allowed, "curvas")
call("create_project", {"project": PA, "tempo": 120})
call("add_track", {"project": PA, "name": "Tono"})
call("add_track", {"project": PA, "name": "Batería", "type": "drums"})
call("write_notes", {"project": PA, "track": "Tono", "notes": [{"pitch": "A4", "start": k / 2, "length": 0.45} for k in range(64)]})
call("set_track", {"project": PA, "track": "Tono", "volume_db": 0})
call("write_drums", {"project": PA, "track": "Batería", "pattern": {"kick": "x...x...x...x...", "hihat": "x.x.x.x.x.x.x.x."}, "bars": 8})
err, sc, txt = render("render_stems", {"project": PA, "folder": os.path.join(allowed, "plano"), "tracks": ["Tono"]})
check(not err and len(sc["files"]) == 1, "tono sin automatizar: " + txt)
flat, rate = wav(sc["files"][0])
err, sc, txt = call("write_automation", {"project": PA, "track": "Tono", "parameter": "volume", "bar": 2,
                                         "points": [{"start": 0, "value": 0, "shape": "curve"}, {"start": 16, "value": -20}]})
check(not err and sc["points_written"] == 2 and [(q["bar"], q["beat"], q["value"]) for q in sc["points"]] == [(2, 1, 0), (6, 1, -20)], "write_automation de 0 a -20 dB en 4 compases: " + txt)
err, sc, txt = render("render_stems", {"project": PA, "folder": os.path.join(allowed, "rampa"), "tracks": ["Tono"]})
ramp, rate = wav(sc["files"][0])
got = [level(ramp[0], rate, 2 + 2 * k) - level(flat[0], rate, 2 + 2 * k) for k in (0.1, 1, 2, 3, 3.9, 5)]
want = [-0.5, -5, -10, -15, -19.5, -20]
check(all(abs(a - b) < 0.1 for a, b in zip(got, want)), "la rampa se oye recta en dB: %s" % [round(x, 2) for x in got])
err, sc, txt = call("set_project", {"project": PA, "tempo": 90})
err, sc, txt = call("read_automation", {"project": PA, "track": "Tono", "parameter": "volume"})
check(not err and [(q["bar"], q["beat"], q["value"]) for q in sc["curves"][0]["points"]] == [(2, 1, 0), (6, 1, -20)] and sc["curves"][0]["points"][0]["shape"] == "curve",
      "al cambiar el tempo los puntos siguen en su compás")
call("set_track", {"project": PA, "track": "Tono", "effects": [{"id": "peq", "params": {"lpSlope": 2}}, {"id": "reverb"}, {"id": "utility"}, {"id": "utility"}]})
err, sc, txt = call("write_automation", {"project": PA, "track": 1, "parameter": "peq.lpFreq", "bar": 1, "points": [{"start": 0, "value": 1000}, {"start": 16, "value": 12000}]})
check(not err and sc["parameter"] == "peq.lpFreq", "barrido del paso-bajo: " + txt)
err, sc, txt = call("write_automation", {"project": PA, "track": 1, "parameter": "utility.width", "points": [{"start": 0, "value": 0}]})
check(err and "2." in txt, "con dos pedales iguales pide la posición: " + txt)
err, sc, txt = call("write_automation", {"project": PA, "track": 1, "parameter": "4.width", "points": [{"bar": 3, "value": 0, "shape": "step"}, {"bar": 5, "value": 1}]})
check(not err and sc["parameter"] == "4.width" and sc["points"][0]["shape"] == "step", "pedal por su posición, en escalón: " + txt)
for bad, why in (({"parameter": "volume", "points": [{"start": 0, "value": 40}]}, "valor fuera de rango"), ({"parameter": "volume", "points": [{"value": 0}]}, "punto sin posición"),
                 ({"parameter": "volume", "points": [{"start": 0, "value": 0}, {"start": 0, "value": -3}]}, "dos puntos a la vez"), ({"parameter": "volume", "points": []}, "sin puntos"),
                 ({"parameter": "delay.time", "points": [{"start": 0, "value": 0}]}, "pedal que no está"), ({"parameter": "volumen", "points": [{"start": 0, "value": 0}]}, "mando que no existe"),
                 ({"parameter": "volume", "points": [{"start": 0, "value": 0, "shape": "line", "bend": 0.5}]}, "bend sin curva")):
    err, sc, txt = call("write_automation", dict(bad, project=PA, track=1))
    check(err, why + ": " + txt[:100])
err, sc, txt = call("write_automation", {"project": PA, "track": "master", "parameter": "volume", "bar": 7, "points": [{"start": 0, "value": 0}, {"start": 8, "value": -60}]})
check(not err and sc["track"] == "master", "fundido del volumen general: " + txt)
# Escribir en medio no toca lo de fuera
err, sc, txt = call("write_automation", {"project": PA, "track": 1, "parameter": "volume", "bar": 3, "points": [{"start": 0, "value": -3}, {"start": 4, "value": -3}]})
err, sc, txt = call("read_automation", {"project": PA, "track": 1, "parameter": "volume"})
check([(q["bar"], q["value"]) for q in sc["curves"][0]["points"]] == [(2, 0), (3, -3), (4, -3), (6, -20)], "escribir un tramo conserva los demás puntos")
# copy_bars y clear_bars: por defecto no tocan las curvas y lo dicen
before = json.dumps(call("read_automation", {"project": PA})[1], sort_keys=True)
err, sc, txt = call("copy_bars", {"project": PA, "from_bar": 1, "bars": 4, "to_bar": 9})
check(not err and "curves_copied" not in sc and any("automatización" in w for w in sc["warnings"]), "copy_bars sin automation avisa")
err, sc, txt = call("clear_bars", {"project": PA, "from_bar": 9, "bars": 4})
check(not err and any("automatización" in w for w in sc.get("warnings", [])), "clear_bars sin automation avisa")
check(json.dumps(call("read_automation", {"project": PA})[1], sort_keys=True) == before, "y ninguna de las dos cambia las curvas")
call("set_project", {"project": PA, "tempo_changes": [{"bar": 9, "tempo": 60}]})
err, sc, txt = call("copy_bars", {"project": PA, "from_bar": 1, "bars": 4, "to_bar": 9, "automation": True})
check(not err and sc["curves_copied"] == 3, "copy_bars con automation (a otro tempo): %s %s" % (txt, sc.get("curves_copied")))
err, sc, txt = call("read_automation", {"project": PA, "track": 1, "parameter": "volume", "from_bar": 9, "bars": 4})
pts = [(q["bar"], q["beat"], q["value"]) for q in sc["curves"][0]["points"]]
check((10, 1, 0) in pts and (11, 1, -3) in pts and (12, 1, -3) in pts, "los puntos copiados caen en su compás: %s" % pts)
err, sc, txt = call("clear_bars", {"project": PA, "from_bar": 9, "bars": 4, "automation": True})
err2, sc2, txt2 = call("read_automation", {"project": PA, "track": 1, "parameter": "volume", "from_bar": 10, "bars": 2})
check(not err and sc["curves_cleared"] >= 1 and sc2["curves"][0]["points"] == [], "clear_bars con automation quita los puntos de dentro")
# Cambiar la cadena: la curva del pedal que sigue se conserva; la del que se va se quita y se avisa
err, sc, txt = call("set_track", {"project": PA, "track": 1, "effects": [{"id": "compressor"}, {"id": "peq", "params": {"lpSlope": 2}}, {"id": "utility"}]})
left = sorted(a["parameter"] for a in sc["automation"])
check(not err and left == ["peq.lpFreq", "volume"] and len(sc["removed_automation"]) == 1 and any("se han quitado" in w for w in sc["warnings"]),
      "effects conserva las curvas de los pedales que siguen y avisa de las demás: %s %s" % (left, sc.get("removed_automation")))
err, sc, txt = call("clear_automation", {"project": PA, "track": 1, "parameter": "peq.lpFreq"})
check(not err and sc["curves_changed"] == 1 and sc["curves_left"] == 1, "clear_automation de un mando: " + txt)
err, sc, txt = call("clear_automation", {"project": PA, "track": "master"})
check(not err and sc["curves_left"] == 0, "clear_automation del máster: " + txt)

# --- Humanizar
PH = os.path.join(allowed, "humano")
call("create_project", {"project": PH, "tempo": 174})
for n in ("A", "B", "C"):
    call("add_track", {"project": PH, "name": n, "type": "drums"})
kit = {"kick": "x...x...x...x...", "snare": "....x.......x...", "hihat": "xxxxxxxxxxxxxxxx"}
def notes_of(track, **kw):
    return call("read_notes", dict(kw, project=PH, track=track))[1]["notes"]
def per_bar(notes):
    return [collections.Counter(n["bar"] for n in notes)[b] for b in range(1, 9)]
feel = {"timing_ms": 12, "velocity_variation": 10, "step_offsets_ms": {"6": -12, "10": -12, "14": -12}, "seed": 7}
err, sc, txt = call("write_drums", dict(feel, project=PH, track="A", pattern=kit, bars=8))
check(not err and sc["notes_written"] == 22 * 8, "write_drums humanizado: " + txt)
call("write_drums", dict(feel, project=PH, track="B", pattern=kit, bars=8))
a, b = notes_of("A"), notes_of("B")
check(a == b and per_bar(a) == [22] * 8, "misma semilla, mismo resultado, y cada nota en su compás: %s" % per_bar(a))
call("write_drums", dict(feel, project=PH, track="B", pattern=kit, bars=8, seed=8))
check(notes_of("B") != a, "otra semilla, otro resultado")
err, sc, txt = call("write_drums", {"project": PH, "track": "C", "pattern": kit, "bars": 8, "step_offsets_ms": {"6": -12}})
at = [n["beat"] for n in notes_of("C", bars=1) if n["pitch"] == 42]
check(abs((at[5] - 2.25) * 60000 / 174 + 12) < 0.4 and all(abs(x - (1 + k / 4)) < 0.002 for k, x in enumerate(at) if k != 5), "la casilla 6 se adelanta 12 ms y las demás no: %.4f" % at[5])
err, sc, txt = call("write_drums", {"project": PH, "track": "C", "pattern": kit, "bars": 8})
straight = notes_of("C")
err, sc, txt = call("humanize_notes", {"project": PH, "tracks": ["C"], "from_bar": 2, "bars": 6, "timing_ms": 15, "velocity_variation": 12, "exclude": ["kick"], "seed": 3})
human = notes_of("C")
kicks = lambda notes: [(n["bar"], n["beat"], n["velocity"]) for n in notes if n["pitch"] == 36]
check(not err and sc["notes_changed"] == 18 * 6 and per_bar(human) == [22] * 8, "humanize_notes: %s %s" % (txt, per_bar(human)))
check(kicks(human) == kicks(straight), "el bombo excluido no se mueve")
check([n for n in human if n["bar"] in (1, 8)] == [n for n in straight if n["bar"] in (1, 8)], "los compases de fuera no cambian")
for frm in (1, 2, 5):
    err, sc, txt = call("copy_bars", {"project": PH, "from_bar": frm, "bars": 4 if frm > 1 else 8, "to_bar": 20, "tracks": ["A", "B", "C"]})
    n = [len(notes_of(t, from_bar=20, bars=4 if frm > 1 else 8)) for t in ("A", "B", "C")]
    check(n == [22 * (4 if frm > 1 else 8)] * 3 and "warnings" not in sc, "copiar desde el compás %d conserva todas las notas: %s" % (frm, n))
# Una nota larga que cruza la barra no se corta
call("add_track", {"project": PH, "name": "Colchón"})
call("write_notes", {"project": PH, "track": "Colchón", "notes": [{"pitch": "C4", "start": 0, "length": 10}, {"pitch": "E4", "start": 4, "length": 1}, {"pitch": "G4", "start": 11, "length": 6}]})
err, sc, txt = call("humanize_notes", {"project": PH, "tracks": ["Colchón"], "from_bar": 2, "bars": 1, "timing_ms": 10})
pad = notes_of("Colchón")
check(not err and [round(n["length"], 2) for n in pad] == [10, 1, 6] and sc["notes_changed"] == 1, "humanizar no corta las notas que cruzan la barra: %s" % [n["length"] for n in pad])
# Proyecto antiguo: una nota adelantada al compás anterior
call("write_notes", {"project": PH, "track": "Colchón", "bar": 40, "notes": [{"pitch": "C4", "start": 3.98, "length": 1}, {"pitch": "E4", "start": 5, "length": 1}]})
err, sc, txt = call("copy_bars", {"project": PH, "from_bar": 41, "bars": 1, "to_bar": 50, "tracks": ["Colchón"]})
check(not err and any("snap_early_ms" in w for w in sc.get("warnings", [])), "copy_bars avisa de la nota que se quedaría fuera")
err, sc, txt = call("humanize_notes", {"project": PH, "tracks": ["Colchón"], "from_bar": 40, "bars": 3, "snap_early_ms": 30})
check(not err and sc.get("notes_snapped") == 1 and [(n["bar"], n["beat"]) for n in notes_of("Colchón", from_bar=40, bars=2)] == [(41, 1), (41, 2)], "snap_early_ms la devuelve a su compás: " + txt)
for bad in ({}, {"timing_ms": 500}, {"step_offsets_ms": {"0": 5}}, {"step_offsets_ms": {"x": 5}}, {"timing_ms": 5, "exclude": ["bombazo"]}):
    err, sc, txt = call("humanize_notes", dict(bad, project=PH))
    check(err, "humanize_notes rechaza %s: %s" % (bad, txt[:80]))
err, sc, txt = call("write_notes", {"project": PH, "track": "Colchón", "bar": 60, "length_beats": 16, "humanize": 1, "seed": 5,
                                    "notes": [{"pitch": "C4", "start": k * 0.5, "length": 0.4} for k in range(32)]})
check([len(notes_of("Colchón", from_bar=60 + k, bars=1)) for k in range(4)] == [8] * 4, "humanize de siempre tampoco saca notas de su compás")

# --- Exportar en segundo plano, por pistas y cancelar
PS = os.path.join(allowed, "larga")
call("create_project", {"project": PS, "tempo": 60})
for k in range(6):
    call("add_track", {"project": PS, "name": "T%d" % (k + 1)})
    call("write_notes", {"project": PS, "track": k + 1, "bar": 1 + k, "notes": [{"pitch": 48 + 5 * k, "start": 0, "length": 60}]})
    call("set_track", {"project": PS, "track": k + 1, "effects": [{"id": "reverb"}, {"id": "saturation"}, {"id": "clipper"}], "volume_db": -12})
call("copy_bars", {"project": PS, "from_bar": 1, "bars": 24, "to_bar": 25, "times": 40})
t0 = time.time()
err, sc, txt = call("render_mix", {"project": PS, "output": os.path.join(allowed, "larga.wav")})
answered = time.time() - t0
check(not err and answered < 5 and sc["state"] in ("queued", "running") and sc["job"], "render_mix responde al momento (%.2f s): %s" % (answered, sc.get("job")))
long_job, long_out = sc["job"], sc["output"]
err, sc, txt = call("render_mix", {"project": PS, "output": os.path.join(allowed, "larga.wav")})
check(not err and sc["output"] != long_out and sc["state"] == "queued", "otra al mismo archivo va a la cola y a otro nombre: " + os.path.basename(sc["output"]))
second = sc["job"]
err, sc, txt = call("write_notes", {"project": PS, "track": 1, "bar": 1, "notes": [{"pitch": 60, "start": 0, "length": 1}]})
check(not err, "se puede seguir componiendo mientras tanto")
err, sc, txt = call("render_status", {"job": long_job, "wait_s": 2})
check(not err and sc["state"] == "running" and 0 <= sc["progress"] < 1, "render_status: %s %s" % (sc.get("stage"), sc.get("progress")))
err, sc, txt = call("render_cancel", {"job": second})
check(not err and sc["state"] == "cancelled", "se quita de la cola")
err, sc, txt = call("render_cancel", {"job": long_job})
check(not err and sc["state"] == "cancelled" and not os.path.exists(long_out), "cancelar para la exportación y borra lo escrito")
err, sc, txt = call("render_cancel", {"job": long_job})
check(err, "no se cancela dos veces")
err, sc, txt = call("render_status", {"job": "render-99-0000"})
check(err, "un identificador que no existe se dice")
err, sc, txt = call("render_status", {})
check(not err and len(sc["jobs"]) >= 5, "render_status sin job las lista todas (%d)" % len(sc["jobs"]))

call("clear_automation", {"project": PA, "track": 1})
call("set_track", {"project": PA, "track": 1, "effects": []})
call("add_track", {"project": PA, "name": "Sala", "type": "bus"})
call("set_track", {"project": PA, "track": "Sala", "effects": [{"id": "reverb"}]})
call("set_track", {"project": PA, "track": "Batería", "sends": [{"bus": "Sala", "level_db": -6}]})
mix_err, mix, txt = render("render_mix", {"project": PA, "output": os.path.join(allowed, "suma.wav")})
err, sc, txt = render("render_stems", {"project": PA, "folder": os.path.join(allowed, "salidas")})
check(not err and [os.path.basename(f) for f in sc["files"]] == ["01 - Tono.wav", "02 - Batería.wav", "03 - Sala.wav"], "render_stems: %s" % [os.path.basename(f) for f in sc.get("files", [])])
stems = [wav(f)[0] for f in sc["files"]]
full, rate = wav(mix["output"])
check(len({len(s[0]) for s in stems}) == 1, "todos duran lo mismo")
length = min(len(full[0]), len(stems[0][0]))
worst = max(abs(full[0][i] - sum(s[0][i] for s in stems)) for i in range(0, length, 7))
check(worst < 1e-5, "alineadas desde el segundo 0, suman la mezcla (diferencia máxima %.1e)" % worst)
err, sc, txt = render("render_stems", {"project": PA, "folder": os.path.join(allowed, "grupos"), "groups": [{"name": "Ritmo", "tracks": ["Batería"]}, {"name": "Resto", "tracks": [1]}]})
check(not err and [os.path.basename(f) for f in sc["files"]] == ["01 - Ritmo.wav", "02 - Resto.wav"], "render_stems por grupos: " + txt)
err, sc, txt = call("render_stems", {"project": PA, "folder": os.path.join(outside, "x")})
check(err, "render_stems no sale de las carpetas permitidas")
err, sc, txt = call("render_stems", {"project": PA, "folder": os.path.join(allowed, "vacio"), "groups": [{"name": "X", "tracks": ["No existe"]}]})
check(err and not os.path.exists(os.path.join(allowed, "vacio")), "grupo con una pista que no existe: " + txt[:80])
err, sc, txt = call("render_mix", {"project": PA, "output": os.path.join(allowed, "espera.wav"), "wait": True})
check(not err and os.path.isfile(sc["output"]) and sc["duration_s"] > 5, "con wait responde al terminar")
# Voz cantada. En las pruebas automáticas no está instalada; con AMT_VOICE=<carpeta del banco> también canta de verdad.
PV = os.path.join(allowed, "Voz")
call("create_project", {"project": PV, "tempo": 120, "beats_per_bar": 4})
call("add_track", {"project": PV, "name": "Melodía", "type": "midi"})
call("write_notes", {"project": PV, "track": 1, "bar": 2, "notes": [{"pitch": n, "start": i, "length": 1} for i, n in enumerate([60, 62, 64, 65, 67, 65, 64, 62])]})
err, sc, txt = call("list_voices", {})
check(not err and sc["voices"][0]["credit"] and sc["voices"][0]["installed"] == bool(VOICE), "list_voices: instalada = %s" % sc["voices"][0]["installed"])
err, sc, txt = call("sing_lyrics", {"project": PV, "track": "Melodía", "lyrics": "Luna de mi alma sola", "preview": True})
check(not err and sc["ok"] and sc["syllables"] == 8 and "al" in sc["sung"], "sing_lyrics preview: " + str(sc.get("sung")))
err, sc, txt = call("sing_lyrics", {"project": PV, "track": 1, "lyrics": "Luna de mi alma tan sola", "preview": True})
check(not err and not sc["ok"] and "mi~al" in sc["problems"], "sobra letra: " + str(sc.get("problems")))
err, sc, txt = call("sing_lyrics", {"project": PV, "track": 1, "lyrics": "Luna 25", "language": "fr"})
check(err, "idioma que no hay: " + txt[:80])
err, sc, txt = call("sing_lyrics", {"project": PV, "track": 1, "lyrics": "Luna sola", "vocal_track": "Melodía"})
check(err, "la voz no va en una pista MIDI: " + txt[:80])
err, sc, txt = call("sing_lyrics", {"project": PV, "track": 1, "lyrics": "Luna de mi alma sola", "draft": True, "vocal_track": "Cantante"})
if not VOICE:
    check(err, "sin la voz instalada no canta y dice por qué: " + txt[:80])
else:
    check(not err and sc["state"] in ("queued", "running"), "sing_lyrics responde al momento: " + str(sc.get("job")))
    first = sc["job"]
    err, sc, txt = call("render_mix", {"project": PV, "output": os.path.join(allowed, "pronto.wav")})
    check(err, "no se exporta sin la voz que falta")
    while True:
        err, sc, txt = call("render_status", {"job": first, "wait_s": 20})
        if err or sc["state"] not in ("queued", "running"):
            break
    check(not err and sc["state"] == "done" and sc["result"]["placed"], "cantada y en su pista: " + txt[:160])
    for again in range(2):      # otra vez el mismo trozo: sustituye, no acumula
        err, sc, txt = call("sing_lyrics", {"project": PV, "track": 1, "lyrics": "Sola de mi alma luna", "draft": True, "vocal_track": "Cantante", "wait": True})
        check(not err, "wait: " + txt[:80])
    err, sc, txt = call("get_project", {"project": PV})
    singer = [t for t in sc["tracks"] if t["name"] == "Cantante"]
    check(len(singer) == 1 and len(singer[0]["clips"]) == 1, "una pista y una toma: " + str(singer))
    err, sc, txt = call("sing_lyrics", {"project": PV, "track": 1, "lyrics": "Luna de mi alma sola", "vocal_track": "Coro"})
    err, sc, txt = call("render_cancel", {"job": sc["job"]})
    check(not err and sc["state"] in ("cancelled", "running"), "cancelar")
    err, sc, txt = render("render_mix", {"project": PV, "output": os.path.join(allowed, "cantada.wav")}) if sc["state"] == "cancelled" else (False, {"integrated_lufs": -20}, "")
    check(not err and sc["integrated_lufs"] > -40, "mezcla con voz")

# Música con IA
PM = os.path.join(allowed, "Música")
call("create_project", {"project": PM, "tempo": 120, "beats_per_bar": 4, "key": "Am"})
call("add_track", {"project": PM, "name": "Tema", "type": "midi"})
call("write_notes", {"project": PM, "track": 1, "bar": 1, "notes": [{"pitch": 57 + (i * 5) % 12, "start": i * 0.75 + (i % 3) * 0.25, "length": 0.4} for i in range(100)]})
call("set_sections", {"project": PM, "sections": [{"name": "Tema A", "bar": 1}, {"name": "Tema B", "bar": 9}]})
def music_job(**a):
    err, sc, txt = call("generate_music", dict({"project": PM, "style": "warm jazz trio"}, **a))
    while not err and sc.get("state") in ("queued", "running"):
        err, sc, txt = call("render_status", {"job": sc["job"], "wait_s": 20})
    return err, sc, txt
err, sc, txt = call("list_music_models", {})
check(not err and sc["ready"] == bool(FAKE_MUSIC) and len(sc["models"]) >= 2 and all(m["credit"] and m["licence"] for m in sc["models"]), "list_music_models: listo = %s" % sc.get("ready"))
if not FAKE_MUSIC:
    err, sc, txt = call("generate_music", {"project": PM, "style": "warm jazz trio"})
    check(err and "Música con IA" in txt, "sin modelo no genera y dice cómo instalarlo: " + txt[:90])
else:
    err, sc, txt = call("generate_music", {"project": PM, "style": "x", "bars": 2})
    check(err and "10 segundos" in txt, "tramo demasiado corto: " + txt[:80])
    err, sc, txt = call("generate_music", {"project": PM, "style": "x", "mode": "create"})
    check(err and "bars" in txt, "create sin compases: " + txt[:80])
    err, sc, txt = call("generate_music", {"project": PM, "style": "x", "tracks": ["No existe"]})
    check(err, "pista que no existe: " + txt[:80])
    err, sc, txt = call("generate_music", {"project": PM, "style": "LENTO"})
    slow = sc["job"]
    check(not err and sc["sources_will_be_muted"], "canción entera: responde al momento y avisa de que silenciará el original")
    err, sc, txt = call("render_mix", {"project": PM, "output": os.path.join(allowed, "pronto2.wav")})
    check(err, "no se exporta con música a medias: " + txt[:80])
    time.sleep(1.5)
    err, sc, txt = call("render_cancel", {"job": slow})
    check(not err and sc["state"] == "cancelled", "cancelar: " + str(sc.get("state")))
    err, sc, txt = music_job(from_bar="Tema B", takes=2, seed=41)
    takes = sc["result"]["takes"] if not err and sc["state"] == "done" else []
    check(len(takes) == 2 and sc["result"]["placed"] and [t["seed"] for t in takes] == [41, 42], "dos tomas en su sitio: " + txt[:160])
    check(all(t["mute"] and t["offset_corrected"] and abs(t["offset_ms"] - 40) < 5 for t in takes), "un trozo: nacen en silencio y con el retraso corregido: " + str(takes)[:200])
    err, sc, txt = call("get_project", {"project": PM})
    names = {t["name"]: t for t in sc["tracks"]}
    check(set(names) == {"Tema", "IA", "IA (toma 2)"} and abs(names["IA"]["clips"][0]["from_bar"] - 9) < 0.01, "pistas nuevas en el compás 9: " + str(list(names)))
    err, sc, txt = music_job(takes=1)
    check(not err and sc["result"]["takes"][0]["track_name"] == "IA 2" and not sc["result"]["takes"][0]["mute"], "la canción entera: suena la toma y no pisa las de antes")
    err, sc, txt = call("get_project", {"project": PM})
    check([t.get("mute") for t in sc["tracks"] if t["name"] == "Tema"] == [True], "y el original queda en silencio")
    call("undo", {"project": PM})
    err, sc, txt = call("get_project", {"project": PM})
    check(len(sc["tracks"]) == 3 and not [t for t in sc["tracks"] if t["name"] == "Tema"][0].get("mute"), "undo lo deshace todo de una vez")
    err, sc, txt = music_job(takes=3, style="FALLA", from_bar=1, bars=8)
    check(not err and len(sc["result"]["takes"]) == 1 and "memoria" in str(sc["result"]["warnings"]), "sin memoria en la segunda: se queda la primera y avisa")
    err, sc, txt = music_job(takes=1, style="ROTO", from_bar=1, bars=8)
    check(not err and sc["state"] == "error" and "unsupported tensor" in sc["error"], "fallo del motor: " + txt[:200])
    err, sc, txt = call("generate_music", {"project": PM, "style": "calm piano", "mode": "create", "from_bar": 1, "bars": 6, "takes": 1, "output_track": "Piano IA", "wait": True})
    check(not err and sc["placed"] and sc["takes"][0]["track_name"] == "Piano IA" and not sc["takes"][0]["mute"] and abs(sc["duration_s"] - 12) < 0.05, "create con wait: " + txt[:100])
    err, sc, txt = call("generate_music", {"project": PM, "style": "calm piano", "mode": "redo", "tracks": ["Piano IA"], "from_bar": 3, "bars": 1, "takes": 2, "lyrics": "[verse]\nhola", "language": "es", "wait": True})
    check(not err and sc["placed"] and len(sc["takes"]) == 2 and abs(sc["duration_s"] - 2) < 0.05 and sc["takes"][0]["track_name"] == "Piano IA", "redo: " + txt[:200])
    err, sc, txt = call("generate_music", {"project": PM, "style": "x", "mode": "redo", "from_bar": 3, "bars": 1})
    check(err, "redo sin pista: se niega")
    err, sc, txt = call("generate_music", {"project": PM, "style": "x", "mode": "create", "bars": 6, "lyrics": "la", "language": "xx"})
    check(err and "language" in txt, "idioma desconocido: se niega")

# --- Diagnóstico del 23-12-2026: lo que se corrigió en la v0.35.0
PD = os.path.join(allowed, "Diagnóstico")
def ok(tool, /, **a):
    err, sc, txt = call(tool, a)
    if err:
        check(False, tool + ": " + txt)
    return sc
def between(x, a, b):
    part = x[int(a * 48000):int(b * 48000)]
    return 10 * math.log10(sum(v * v for v in part) / max(1, len(part)) + 1e-20)
def pitch_of(x, a, b):
    """Frecuencia por cruces de cero hacia arriba (para un sonido grave y limpio)."""
    at = [i for i in range(int(a * 48000) + 1, int(b * 48000)) if x[i - 1] < 0 <= x[i]]
    return (len(at) - 1) * 48000 / (at[-1] - at[0]) if len(at) > 2 else 0.0

ok("create_project", project=PD, tempo=120, key="Am")
ok("add_track", project=PD, name="Bajo")
check(ok("get_project", project=PD)["tracks"][0]["volume_db"] == -10, "las pistas nuevas empiezan a -10 dB")
lost = 0
for seed in range(100):
    ok("write_notes", project=PD, track="Bajo", bar=11, notes=[{"pitch": 40, "start": 0, "length": 4}])
    ok("write_notes", project=PD, track="Bajo", bar=9, notes=[{"pitch": 45, "start": i / 2, "length": 0.5} for i in range(16)], humanize=1, seed=seed)
    lost += [n["pitch"] for n in ok("read_notes", project=PD, track="Bajo", from_bar=11, bars=1)["notes"]] != [40]
check(lost == 0, "humanizar no borra la nota del compás siguiente (100 semillas)")
sc = ok("write_notes", project=PD, track="Bajo", bar=9, notes=[{"pitch": 45, "start": 0, "length": 1}])
check(sc["notes_removed"] == 8, "notes_removed dice lo que se ha sustituido")

# 808 que baja de Si a Mi en medio pulso
ok("add_track", project=PD, name="808", instrument={"source": "synth", "preset": "Inicial", "params": {"osc1Wave": "Seno", "attack": 1}}, volume_db=0)
ok("write_notes", project=PD, track=2, notes=[{"pitch": "B2", "start": 0, "length": 4, "bend": [{"at": 1, "semitones": 0}, {"at": 1.5, "semitones": -7}]}])
check(ok("set_track", project=PD, track="808", mute=False)["track"] == 2, "una pista puede llamarse 808")
ok("clear_bars", project=PD, from_bar=9, bars=8)
err, sc, txt = render("render_mix", {"project": PD, "output": os.path.join(allowed, "808.wav")})
x = wav(sc["output"])[0][0]
check(abs(pitch_of(x, 0.1, 0.48) - 123.47) < 0.3 and abs(pitch_of(x, 0.8, 1.8) - 82.41) < 0.3, "bend: el 808 va de Si a Mi (%.2f → %.2f Hz)" % (pitch_of(x, 0.1, 0.48), pitch_of(x, 0.8, 1.8)))

# Un tramo suena igual que en la canción entera
ok("write_bass", project=PD, track=1, progression="Am F C G", repeat=3)
ok("add_track", project=PD, name="Batería", type="drums"); ok("write_drums", project=PD, track=3, bars=12, rhythm="Pop")
ok("set_track", project=PD, track=1, effects=[{"id": "chorus"}, {"id": "delay", "params": {"sync": "1/8."}}, {"id": "reverb", "params": {"decay": 1.5}}])
ok("set_sections", project=PD, sections=[{"name": "Estrofa", "bar": 1, "energy": 4}, {"name": "Estribillo", "bar": 5, "energy": 8}, {"name": "Estribillo", "bar": 9, "bars": 4}])
err, whole, txt = render("render_mix", {"project": PD, "output": os.path.join(allowed, "entera.wav")})
err, part, txt = render("render_mix", {"project": PD, "output": os.path.join(allowed, "tramo.wav"), "from_bar": "Estribillo 2"})
a, b = wav(whole["output"])[0][0], wav(part["output"])[0][0]
a = a[16 * 48000:16 * 48000 + len(b)]
check(abs(len(b) / 48000 - 8) < 0.01, "from_bar con el nombre de una sección (%.2f s)" % (len(b) / 48000))
check(between([u - v for u, v in zip(a, b)], 0, 8) < between(a, 0, 8) - 60, "el tramo suena igual que en la canción entera")

# Editar, deshacer, simular y agrupar
before = ok("read_notes", project=PD, track=3)["notes"]
sc = ok("clear_bars", project=PD, from_bar=1, bars=2, tracks=[3], simulate=True)
check(sc["simulated"] and sc["notes_removed"] > 0 and ok("read_notes", project=PD, track=3)["notes"] == before, "simulate no cambia nada")
sc = ok("edit_notes", project=PD, track=3, pitch="kick", steps=[1], delete=True)
after = ok("read_notes", project=PD, track=3)["notes"]
check(sc["notes_removed"] == 12 and len(after) == len(before) - 12, "edit_notes borra solo lo que cumple el filtro")
ok("undo", project=PD)
check(ok("read_notes", project=PD, track=3)["notes"] == before, "undo")
err, sc, txt = call("batch", {"project": PD, "steps": [{"tool": "set_track", "args": {"track": 1, "volume_db": -3}}, {"tool": "remove_track", "args": {"track": "Nadie"}}]})
check(err and ok("get_project", project=PD)["tracks"][0]["volume_db"] == -10, "batch: si un paso falla no se hace ninguno")
sc = ok("batch", project=PD, steps=[{"tool": "set_track", "args": {"track": 1, "volume_db": -3}}, {"tool": "write_controls", "args": {"track": 1, "controller": "expression", "points": [{"start": 0, "value": 20}, {"start": 8, "value": 127}]}}])
notes = ok("read_notes", project=PD, track=1)
check(sc["steps_done"] == 2 and len(notes["notes"]) > 40 and [c["value"] for c in notes["controls"]] == [20, 127], "batch y write_controls")
ok("duplicate_project", project=PD, to=os.path.join(allowed, "Diagnóstico copia"))
check(ok("get_project", project=os.path.join(allowed, "Diagnóstico copia"))["tracks"][0]["volume_db"] == -3, "duplicate_project")

# El audio sigue al tempo, y se puede editar
ok("import_audio", project=PD, path=part["output"], name="Audio")
err, sc, txt = call("set_project", {"project": PD, "tempo": 90})
check(err and "stretch" in txt, "cambiar el tempo con audio pide decidir")
ok("set_project", project=PD, tempo=90, audio="stretch")
clip = ok("get_project", project=PD)["tracks"][3]["clips"][0]
check(abs(clip["bars"] - 4) < 0.01 and abs(clip["seconds"] - 8 * 120 / 90) < 0.01, "el audio se estira con el tempo: " + str(clip))
sc = ok("edit_clip", project=PD, track="Audio", trim_start_s=1, fade_in_s=0.5, gain_db=-6, transpose=2, stretch=0.5)
check(abs(sc["clip"]["seconds"] - (clip["seconds"] - 1) / 2) < 0.01 and sc["clip"]["gain_db"] == -6, "edit_clip")
sc = ok("measure_mix", project=PD, lead="Bajo")
check([x["section"] for x in sc["sections"]] == ["Estrofa", "Estribillo", "Estribillo"] and sc["lead"] == "Bajo" and all(x["mix"]["lufs"] > -60 for x in sc["sections"]), "measure_mix por secciones")
sc = ok("compare_audio", path=whole["output"], reference=whole["output"])
check(max(abs(x["difference_db"]) for x in sc["bands"]) == 0, "compare_audio: consigo misma no hay diferencia")
sc = ok("check_song", project=PD)
check(any(f["kind"] == "repetition" for f in sc["findings"]), "check_song: " + str(len(sc["findings"])) + " avisos")

# Un instrumento por su ruta, y buscar en una carpeta
sfz = os.path.join(allowed, "instrumento"); os.makedirs(sfz)
with open(os.path.join(sfz, "tono.wav"), "wb") as f:
    pcm = struct.pack("<48000h", *[int(8000 * math.sin(2 * math.pi * 440 * i / 48000)) for i in range(48000)])
    f.write(b"RIFF" + struct.pack("<I", 36 + len(pcm)) + b"WAVEfmt " + struct.pack("<IHHIIHH", 16, 1, 1, 48000, 96000, 2, 16) + b"data" + struct.pack("<I", len(pcm)) + pcm)
open(os.path.join(sfz, "cc131.sfz"), "w").write("<region> sample=tono.wav pitch_keycenter=69 amp_veltrack=0 volume_oncc131=-24\n")
PI = os.path.join(allowed, "Por ruta")
ok("create_project", project=PI, tempo=120)
ok("add_track", project=PI, name="SFZ", instrument={"source": "library", "path": os.path.join(sfz, "cc131.sfz")})
ok("write_notes", project=PI, track=1, notes=[{"pitch": 69, "start": 0, "length": 1, "velocity": 1}, {"pitch": 69, "start": 4, "length": 1, "velocity": 127}])
err, sc, txt = render("render_mix", {"project": PI, "output": os.path.join(allowed, "cc131.wav")})
x = wav(sc["output"])[0][0]
check(abs(between(x, 0.1, 0.4) - between(x, 2.1, 2.4) - 24) < 1.0, "cc131: a fuerza 127, 24 dB menos (%.1f)" % (between(x, 0.1, 0.4) - between(x, 2.1, 2.4)))
check(ok("scan_library", folder=sfz)["new"] == 1 and len(ok("list_instruments", search="cc131")["library"]) == 1, "scan_library")

# Se cierra con una exportación a medias: sale enseguida y no deja restos
err, sc, txt = call("render_mix", {"project": PS, "output": os.path.join(allowed, "restos.wav")})
call("render_status", {"job": sc["job"], "wait_s": 1})
unfinished = sc["output"]

p.stdin.close()
p.wait(timeout=60)
check(p.returncode == 0, "sale al cerrar stdin")
check(not os.path.exists(unfinished), "la exportación a medias no deja restos")
if os.environ.get("AMT_KEEP"):
    print("Carpeta conservada:", root)
else:
    shutil.rmtree(root, ignore_errors=True)
print("FALLOS", fails)
sys.exit(1 if fails else 0)
