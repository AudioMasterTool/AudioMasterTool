#!/usr/bin/env python3
"""Prueba del servidor MCP de AudioMasterToolCLI (solo biblioteca estándar de Python).

Uso: python mcp_smoke.py <ruta de AudioMasterToolCLI>
Crea una carpeta temporal con un WAV de prueba y la borra al acabar. Sale con 1 si algo falla.
"""
import json, math, os, queue, shutil, struct, subprocess, sys, tempfile, threading, time, wave

if len(sys.argv) != 2:
    sys.exit(__doc__)
C = sys.argv[1]
root = tempfile.mkdtemp(prefix="amt-mcp-")
allowed = os.path.join(root, "permitida"); outside = os.path.join(root, "fuera")
os.makedirs(allowed); os.makedirs(outside)

def click_track(path, bpm=120.0, seconds=30.0, sr=44100):
    """Clics de 1 kHz a 'bpm', estéreo de 16 bits."""
    frames = bytearray()
    beat = 60.0 / bpm
    for i in range(int(seconds * sr)):
        t = i / sr
        phase = t % beat
        v = math.sin(2 * math.pi * 1000 * t) * math.exp(-phase * 40) * 0.7 if phase < 0.1 else 0.0
        s = int(v * 32767)
        frames += struct.pack("<hh", s, s)
    with wave.open(path, "wb") as w:
        w.setnchannels(2); w.setsampwidth(2); w.setframerate(sr); w.writeframes(bytes(frames))

SONG = os.path.join(allowed, "Canción á.wav")
click_track(SONG)
# Para cancelar hace falta un análisis que dure: 30 s de audio se analizan en menos de 0,3 s en una
# máquina rápida y entonces la respuesta llega antes que la cancelación (carrera en la prueba, no fallo).
LONG = os.path.join(allowed, "larga.wav")
with wave.open(SONG, "rb") as src:
    params, data = src.getparams(), src.readframes(src.getnframes())
with wave.open(LONG, "wb") as w:
    w.setparams(params); w.writeframes(data * 20)   # 10 minutos
shutil.copy(SONG, os.path.join(outside, "x.wav"))
# Mensajes en español: las comprobaciones de texto son en español
p=subprocess.Popen([C,"--lang","es","--mcp","--allow",allowed],stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=subprocess.DEVNULL)
q=queue.Queue()
def reader():
    for line in p.stdout:
        q.put(line)
threading.Thread(target=reader,daemon=True).start()
def send(m): p.stdin.write((json.dumps(m)+"\n").encode()); p.stdin.flush()
def recv(timeout=60):
    line=q.get(timeout=timeout)
    s=line.decode()
    assert s.endswith("\n") and "\n" not in s[:-1]
    return json.loads(s)
fails=0
def check(c,msg):
    global fails
    print(("ok  " if c else "FALLO ")+msg)
    if not c: fails+=1
# legacy
send({"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":"2025-06-18","capabilities":{},"clientInfo":{"name":"t","version":"1"}}})
r=recv(); check(r["result"]["protocolVersion"]=="2025-06-18" and "tools" in r["result"]["capabilities"],"initialize 2025-06-18")
send({"jsonrpc":"2.0","method":"notifications/initialized"})
send({"jsonrpc":"2.0","id":2,"method":"initialize","params":{"protocolVersion":"1999-01-01"}})
r=recv(); check(r["result"]["protocolVersion"]=="2025-11-25","initialize version desconocida -> 2025-11-25")
send({"jsonrpc":"2.0","id":3,"method":"tools/list"})
r=recv(); names=[t["name"] for t in r["result"]["tools"]]; check(len(names)==34 and set(["audio_info","analyze_audio","measure_loudness","list_mastering_presets","master_audio","convert_audio","read_tags","write_tags"])<=set(names) and "resultType" not in r["result"],"tools/list legacy: %d herramientas"%len(names))
send({"jsonrpc":"2.0","id":"a","method":"tools/call","params":{"name":"audio_info","arguments":{"path":SONG}}})
r=recv(); check(r["id"]=="a" and not r["result"]["isError"] and r["result"]["structuredContent"]["sample_rate"]==44100,"audio_info con acento")
send({"jsonrpc":"2.0","id":4,"method":"tools/call","params":{"name":"nope","arguments":{}}})
r=recv(); check(r["error"]["code"]==-32602,"herramienta desconocida -32602")
send({"jsonrpc":"2.0","id":5,"method":"tools/call","params":{"name":"audio_info","arguments":{"path":os.path.join(outside, "x.wav")}}})
r=recv(); check(r["result"]["isError"] and "fuera" in r["result"]["content"][0]["text"],"fuera de carpeta permitida")
send({"jsonrpc":"2.0","id":6,"method":"tools/call","params":{"name":"audio_info","arguments":{"path":SONG,"extra":1}}})
r=recv(); check(r["result"]["isError"],"argumento desconocido rechazado")
p.stdin.write(b"{esto no es json\n"); p.stdin.flush()
r=recv(); check(r["error"]["code"]==-32700 and r["id"] is None,"parse error")
send([{"jsonrpc":"2.0","id":7,"method":"ping"}])
r=recv(); check(r["error"]["code"]==-32600,"lote rechazado")
send({"jsonrpc":"2.0","id":8,"method":"foo/bar"})
r=recv(); check(r["error"]["code"]==-32601,"metodo desconocido")
# modern
meta={"io.modelcontextprotocol/protocolVersion":"2026-07-28","io.modelcontextprotocol/clientInfo":{"name":"t","version":"1"},"io.modelcontextprotocol/clientCapabilities":{}}
send({"jsonrpc":"2.0","id":"d","method":"server/discover","params":{"_meta":meta}})
r=recv(); check(r["result"]["resultType"]=="complete" and r["result"]["supportedVersions"]==["2026-07-28"] and r["result"]["_meta"]["io.modelcontextprotocol/serverInfo"]["name"]=="audiomastertool","server/discover")
send({"jsonrpc":"2.0","id":9,"method":"tools/list","params":{"_meta":dict(meta,**{"io.modelcontextprotocol/protocolVersion":"1900-01-01"})}})
r=recv(); check(r["error"]["code"]==-32022 and r["error"]["data"]["requested"]=="1900-01-01" and "2026-07-28" in r["error"]["data"]["supported"],"version moderna no soportada -32022")
# progreso + resultado moderno
send({"jsonrpc":"2.0","id":10,"method":"tools/call","params":{"_meta":dict(meta,progressToken="pt"),"name":"analyze_audio","arguments":{"path":SONG,"note_names":"solfege"}}})
prog=0
while True:
    r=recv(120)
    if r.get("method")=="notifications/progress":
        assert r["params"]["progressToken"]=="pt"; prog+=1; continue
    break
check(prog>3 and r["id"]==10 and r["result"]["resultType"]=="complete" and abs(r["result"]["structuredContent"]["tempo"]["bpm"]-120)<1,"analyze moderno con %d avisos de progreso"%prog)
check(" mayor" in r["result"]["structuredContent"]["key"]["name"] or " menor" in r["result"]["structuredContent"]["key"]["name"],"nombres en solfeo: "+r["result"]["structuredContent"]["key"]["name"])
# cancelar
send({"jsonrpc":"2.0","id":11,"method":"tools/call","params":{"name":"analyze_audio","arguments":{"path":LONG}}})
time.sleep(0.3)
send({"jsonrpc":"2.0","method":"notifications/cancelled","params":{"requestId":11,"reason":"prueba"}})
send({"jsonrpc":"2.0","id":12,"method":"ping"})
r=recv(); check(r["id"]==12,"ping responde mientras/tras cancelar")
send({"jsonrpc":"2.0","id":13,"method":"tools/call","params":{"name":"list_mastering_presets","arguments":{}}})
r=recv(120); check(r["id"]==13,"la petición cancelada no responde (siguiente id=%s)"%r.get("id"))
# masterizar (archivo nuevo, nunca encima)
MASTER = os.path.join(allowed, "m.wav")
send({"jsonrpc":"2.0","id":20,"method":"tools/call","params":{"name":"master_audio","arguments":{"input":SONG,"output":MASTER,"preset":"transparente"}}})
r=recv(300); check(not r["result"]["isError"] and r["result"]["structuredContent"]["output"]==MASTER,"master_audio")
send({"jsonrpc":"2.0","id":21,"method":"tools/call","params":{"name":"master_audio","arguments":{"input":SONG,"output":MASTER}}})
r=recv(300); check(not r["result"]["isError"] and r["result"]["structuredContent"]["output"]!=MASTER,"no sobrescribe: "+r["result"]["structuredContent"].get("output",""))
send({"jsonrpc":"2.0","id":22,"method":"tools/call","params":{"name":"master_audio","arguments":{"input":SONG,"output":SONG}}})
r=recv(60); check(r["result"]["isError"],"no escribe encima del original")
# escribir etiquetas
send({"jsonrpc":"2.0","id":14,"method":"tools/call","params":{"name":"write_tags","arguments":{"path":MASTER,"tags":{"title":"Título ñ","bpm":120}}}})
r=recv(60); check(not r["result"]["isError"],"write_tags: "+r["result"]["content"][0]["text"])
send({"jsonrpc":"2.0","id":15,"method":"tools/call","params":{"name":"read_tags","arguments":{"path":MASTER}}})
r=recv(); check(r["result"]["structuredContent"]["tags"]["title"]=="Título ñ" and r["result"]["structuredContent"]["tags"]["bpm"]=="120","read_tags tras escribir")
send({"jsonrpc":"2.0","id":16,"method":"tools/call","params":{"name":"convert_audio","arguments":{"input":MASTER,"output":os.path.join(allowed, "c.flac")}}})
r=recv(60); sc=r["result"].get("structuredContent",{}); check(not r["result"]["isError"] and sc.get("tags_copied")==True,"convert a FLAC con etiquetas: "+r["result"]["content"][0]["text"][:120])
p.stdin.close()
p.wait(timeout=60)
check(p.returncode==0,"sale al cerrar stdin")
shutil.rmtree(root, ignore_errors=True)
print("FALLOS", fails)
sys.exit(1 if fails else 0)
