# Usar AudioMasterTool con una IA

[English](using-with-ai.md) · **Español** · [Volver al inicio](../README.es.md)

`AudioMasterToolCLI` (se compila con la aplicación y se copia a su carpeta) expone sin interfaz **49 herramientas** con
argumentos y resultados en JSON, desde la línea de órdenes o como **servidor MCP** para un asistente de IA.

## Conectarlo a un asistente (Claude Desktop, Claude Code...)

**Lo más cómodo (Claude Desktop en Windows)**: marca la casilla *Conectar con Claude Desktop* al instalar AudioMasterTool.
Si ya lo tienes instalado, cierra Claude y ejecuta el script que va en la carpeta del programa:

```powershell
powershell -ExecutionPolicy Bypass -File conectar-con-claude.ps1
```

Añade la entrada sin tocar el resto de la configuración (guarda una copia) y usa `Música\IA` como carpeta permitida; con
`-Carpeta` se elige otra.

**A mano**, en *Configuración → Desarrollador → Editar configuración* (`claude_desktop_config.json`):

```json
{ "mcpServers": { "audiomastertool": {
    "command": "C:\\Users\\yo\\AppData\\Local\\Programs\\AudioMasterTool\\AudioMasterToolCLI.exe",
    "args": ["--mcp", "--allow", "C:\\Users\\yo\\Music\\IA"] } } }
```

Cambia las rutas por las tuyas: `command` es donde está `AudioMasterToolCLI.exe` (junto a `AudioMasterTool.exe`) y
`--allow`, la carpeta donde la IA puede leer y escribir (se puede repetir).

Reinicia el asistente y pídele, por ejemplo:

> Hazme una balada pop en Do mayor a 92 BPM con piano, bajo, cuerdas y batería, con intro, estrofa y estribillo, y
> exporta la mezcla masterizada.

## Herramientas

| Grupo | Herramientas |
|---|---|
| Audio | `audio_info`, `analyze_audio` (tempo, compás, tonalidad, acordes, sonoridad), `measure_loudness`, `list_mastering_presets`, `master_audio`, `convert_audio`, `read_tags`, `write_tags` |
| Catálogos | `list_instruments` (incluidos, SoundFont/SFZ de la biblioteca y lista General MIDI), `list_effects` (32 pedales con sus mandos y 56 presets), `list_styles` (estilos de acordes y bajo, 42 ritmos de batería, nombres de la batería) |
| Proyecto | `create_project`, `get_project`, `set_project` (tempo, compás, volumen general, título, tonalidad, notas y letra) |
| Exportar | `render_mix` (la mezcla) y `render_stems` (pistas o grupos por separado, alineados desde el segundo 0), en segundo plano: devuelven un identificador; `render_status` (progreso y resultado) y `render_cancel` |
| Automatizar | `write_automation`, `read_automation`, `clear_automation` (volumen, panorama, envíos, pedales y máster, por compases y pulsos) |
| Pistas | `add_track` (midi, drums o audio, con instrumento), `set_track` (nombre, volumen, panorama, silencio, solo, instrumento, efectos), `remove_track`, `set_master` |
| Escribir | `write_chords` (progresión → notas en 8 estilos: bloque, colchón, corcheas, contratiempo, arpegios, rasgueo, balada), `write_bass` (7 estilos: mantenido, negras, corcheas, fundamental-quinta, octavas, caminante, sincopado), `write_drums` (ritmo de fábrica o patrón propio `x...x...`, redoble y platillo), `write_notes` (melodías nota a nota), `humanize_notes` (variar tiempo y fuerza de lo ya escrito), `edit_notes` (borrar, mover, transportar o cambiar la fuerza por filtro), `write_controls` (expresión, modulación, pedal), `read_notes` |
| Estructura | `copy_bars` (repetir estrofas y estribillos), `clear_bars`, `set_sections` (nombres y energía), `import_audio` (por ejemplo una voz grabada), `edit_clip` (recortar, fundir, estirar, transportar, invertir, dividir) |
| Revisar | `measure_mix` (cada pista por secciones y qué tapa a la protagonista), `compare_audio` (con una referencia, a igual sonoridad), `check_song` (choques, monotonía, huecos, registros) |
| Seguridad del trabajo | `batch` (varias órdenes, todas o ninguna), `undo`, `duplicate_project`, y `simulate: true` en las que cambian el proyecto |
| Biblioteca | `scan_library` (busca instrumentos nuevos) |

Cómo trabaja:

- Los tiempos van en **compases y pulsos**: `bar` (desde 1) dice dónde empieza lo que se escribe y las notas llevan
  `start` y `length` en pulsos desde ahí. Las notas se escriben `"C4"` (Do central), `"F#3"`, `"Sib2"` o con su número MIDI.
- Las progresiones se escriben como en un cancionero: `"Am F C G"` (un acorde por compás), `"Am | F G | C"` (barras de
  compás), `"Am:2 F:2"` (pulsos); cifrado inglés o español (`Lam`, `Sol7`, `Do/Mi`). Los acordes se enlazan (cada uno en
  la inversión más cercana al anterior) y, si la canción tiene tonalidad, la respuesta da sus grados (`Am (vi)`).
- Escribir en un tramo **sustituye** lo que hubiera en él (o lo conserva con `mode: "merge"`); `humanize` añade
  pequeñas variaciones de fuerza y tiempo para que no suene a máquina, y `timing_ms`, `velocity_variation` y `step_offsets_ms` las dan
  con unidades. Ninguna nota sale de su compás y la misma `seed` da siempre lo mismo.
- `copy_bars` y `clear_bars` no tocan la automatización salvo con `automation: true` (y avisan si la hay). Si `set_track` cambia la cadena de
  efectos, las curvas de los pedales que siguen se conservan y las de los demás se quitan, con aviso (`removed_automation`).
- Cambiar el tempo con `set_project` mueve y estira las notas para que sigan en sus compases. Si hay audio, se pide `audio`: `stretch` (se estira
  sin cambiar el tono) o `keep` (se queda en los mismos segundos).
- Las notas admiten `bend` (puntos en semitonos), `vibrato` y `articulation` (la tecla que la elige en un SFZ, por su nombre). El sintetizador
  (`{"source":"synth"}`) tiene 45 mandos que se ponen con `params` y se automatizan como `synth.cutoff`.
- `render_mix` y `render_stems` admiten `from_bar` y `bars`: calculan solo ese trozo, con los ecos y los compresores ya en marcha. Donde se pide un
  compás vale también el nombre de una sección (`"Estribillo 2"`).
- Los instrumentos de la biblioteca se miden una vez y se igualan de nivel (`gain_db` lo cambia), y las pistas nuevas empiezan a -10 dB.
- El proyecto es un proyecto normal del Estudio: se abre en el programa (*Estudio → Abrir*) para escucharlo y seguir
  a mano. **Si está abierto mientras la IA trabaja, el Estudio carga cada cambio solo** (si tú tienes cambios sin
  guardar, pregunta antes). Los datos de la canción (título, artista, tonalidad, notas y letra) quedan en
  `cancion.json`, dentro de la carpeta del proyecto.
- Para comprobar su trabajo, la IA puede exportar con `render_mix`, esperar a que termine con `render_status` y pasarle `analyze_audio` (tempo, tonalidad y
  acordes de lo que suena de verdad) y `measure_loudness`; después, `master_audio`.

Sonidos: sin nada instalado hay un sintetizador sencillo y una batería sintetizada. Para piano, bajo, cuerdas, vientos y
batería realistas, descarga **GeneralUser GS** en *Biblioteca* (dentro del programa): la IA lo usa con
`{"source":"library","name":"GeneralUser GS","gm_program":N}` (los 128 programas General MIDI). El servidor solo lee
los SoundFont y SFZ que están en la biblioteca del programa (`library.xml`) o, por su ruta (`path`), en las carpetas permitidas; los plugins VST3 se usan desde el programa.
**Voz cantada**: `sing_lyrics` canta una letra con la melodía de una pista MIDI y `list_voices` dice si la voz está instalada. Usa CHiAKi, que
el usuario instala una vez desde el Estudio (*Cantar con letra...*), con el instalador o con `AudioMasterToolCLI install-voice --accept-terms`.
Al publicar hay que poner el crédito: *Vocal: CHiAKi (DiffSinger)*.

**Música con IA**: `generate_music` hace que un modelo (ACE-Step 1.5, MIT) vuelva a tocar unas pistas con un sonido más real, o cree música instrumental desde una
descripción. `list_music_models` dice si está instalado y qué tarjeta gráfica hay. Funciona en el equipo con Vulkan (AMD, NVIDIA o Intel) y solo en Windows. El modelo lo
instala el usuario desde el Estudio (*Pista → Música con IA...*, que también parte de cero o de un archivo de audio) o con `AudioMasterToolCLI install-music [ace-step-turbo|ace-step-xl-turbo]` (6,2 o 10,7 GB).

## Línea de órdenes

- `AudioMasterToolCLI analyze <archivo>` (también `info`, `loudness`, `tags`, `presets`), `call <herramienta> '<json>'`
  y `--list-tools` (definiciones con JSON Schema). `--library <archivo>` usa otro `library.xml`.
- `AudioMasterToolCLI --mcp [--allow <carpeta>]...`: servidor MCP por stdio (`src/ai/McpServer`), JSON-RPC 2.0 de una
  línea por mensaje. Sirve a clientes antiguos (saludo `initialize`, versiones 2025-11-25, 2025-06-18, 2025-03-26 y
  2024-11-05) y a los de la revisión 2026-07-28 (sin saludo, versión en `_meta` de cada petición, `server/discover`,
  `resultType`, error -32022 con las versiones admitidas). Las herramientas se ejecutan en un hilo propio, de una en
  una (cola de 8): admite `notifications/cancelled` y manda `notifications/progress` si la petición trae
  `progressToken`. Las instrucciones del servidor explican a la IA el flujo para componer.
- Seguridad: rutas completas; con `--allow` solo se lee y escribe dentro de esas carpetas (se resuelven enlaces y
  `..`); sin `--allow` no se escribe nada. Nunca se sobrescribe ni se toca el original (si el destino existe se usa un
  nombre libre y se devuelve). `write_tags` es la única que modifica un archivo de audio, y lo hace sobre una copia que
  se comprueba. Los proyectos solo se crean en carpetas nuevas y solo aceptan tomas de dentro de su carpeta. Se
  rechazan argumentos desconocidos y valores fuera de rango.
- Pruebas: `python tests/cli/mcp_smoke.py <AudioMasterToolCLI>` (saludo, versiones, errores, progreso, cancelación,
  carpetas permitidas, no sobrescribir, etiquetas y conversión) y `python tests/cli/compose_e2e.py <AudioMasterToolCLI>`
  (compone una canción entera, la mezcla, la exporta y comprueba con el análisis que el tempo y la tonalidad son los
  escritos). GitHub Actions las pasa en Windows en cada compilación.
