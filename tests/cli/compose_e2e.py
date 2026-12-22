#!/usr/bin/env python3
"""Prueba de principio a fin de las herramientas de composición del servidor MCP (solo biblioteca estándar).

Uso: python compose_e2e.py <ruta de AudioMasterToolCLI> [library.xml]
Compone una canción corta (acordes, bajo, batería y melodía), monta la estructura, mezcla, la exporta
y comprueba con analyze_audio que el tempo y la tonalidad son los escritos. Crea una carpeta temporal
y la borra al acabar. Sale con 1 si algo falla.
"""
import json, os, queue, re, shutil, subprocess, sys, tempfile, threading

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

send({"jsonrpc": "2.0", "id": 1, "method": "initialize", "params": {"protocolVersion": "2025-06-18", "capabilities": {}, "clientInfo": {"name": "t", "version": "1"}}})
r = recv(); check("create_project" in r["result"]["instructions"], "las instrucciones explican cómo componer")
send({"jsonrpc": "2.0", "method": "notifications/initialized"})
send({"jsonrpc": "2.0", "id": 2, "method": "tools/list"})
r = recv(); names = [t["name"] for t in r["result"]["tools"]]
check(len(names) == 27 and "write_chords" in names and "render_mix" in names, "tools/list: %d herramientas" % len(names))
for t in r["result"]["tools"]:
    s = t["inputSchema"]
    assert s["type"] == "object" and s["additionalProperties"] is False, t["name"]

# --- Catálogos
err, sc, txt = call("list_instruments", {})
check(not err and len(sc["builtin"]) == 2, "list_instruments: " + txt)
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
err, sc, txt = call("render_mix", {"project": PROJECT, "output": MIX, "normalize_lufs": -14})
seconds = 16 * 4 * 60 / 100
check(not err and os.path.isfile(MIX) and seconds <= sc["duration_s"] <= seconds + 21, "render_mix: " + txt)
check(not err and -15.5 <= sc["integrated_lufs"] <= -13.9 and sc["true_peak_dbtp"] <= -0.95,
      "sonoridad cerca de -14 LUFS (%.1f) y picos bajo -1 dBTP (%.1f)" % (sc.get("integrated_lufs", 0), sc.get("true_peak_dbtp", 0)))
err, sc2, txt = call("render_mix", {"project": PROJECT, "output": MIX})
check(not err and sc2["output"] != MIX, "no sobrescribe la mezcla anterior")
err, sc, txt = call("render_mix", {"project": PROJECT, "output": os.path.join(outside, "m.wav")})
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
err, sc, txt = call("render_mix", {"project": P174, "output": os.path.join(allowed, "174.wav"), "normalize_lufs": -10})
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
err, sc, txt = call("render_mix", {"project": PM, "output": out})
check(not err and sc["duration_s"] > 5, "mezcla con buses y automatización: " + txt)

p.stdin.close()
p.wait(timeout=60)
check(p.returncode == 0, "sale al cerrar stdin")
if os.environ.get("AMT_KEEP"):
    print("Carpeta conservada:", root)
else:
    shutil.rmtree(root, ignore_errors=True)
print("FALLOS", fails)
sys.exit(1 if fails else 0)
