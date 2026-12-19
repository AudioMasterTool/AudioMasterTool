# Revisión técnica de AudioMasterTool (v0.23.0, 19-12-2026)

Revisión hecha con ojos de técnico de sonido y productor: compilación completa en Linux, los 140 tests, la
prueba del servidor MCP y uso real del programa (mesa de DJ, estudio, analizar, masterizar, editor) con un
dispositivo de audio virtual. Lo que se ha corregido va primero; después, lo que conviene hacer más adelante.

## Corregido en esta versión

### Fallos

| Dónde | Fallo | Arreglo |
|---|---|---|
| Mesa de DJ | Los puntos de memoria, el bucle activo y el botón de grabar nunca se veían encendidos: el aspecto de los botones ignoraba su color | El aspecto respeta el color propio de un botón; memoria y bucle se encienden con el color del plato y GRABAR en rojo |
| Mesa de DJ | La lista de canciones dejaba texto superpuesto al cargar un plato (solo se repintaba un trozo) | Se repinta entera cuando cambia lo cargado, el tempo o lo que suena |
| Mesa de DJ | El fader de tempo y la vista ampliada tenían alturas fijas: con la ventana grande sobraba medio plato vacío | La vista ampliada ocupa el sitio libre y el fader de tempo va a toda la altura |
| Mesa de DJ | Con auriculares por las salidas 3-4 y una interfaz de 2 salidas, el CUE no sonaba en ningún sitio y no se avisaba | Aviso en la barra de la mesa |
| Mesa de DJ | Al mezclar CUE y máster en los auriculares, el mismo plato llegaba dos veces con 1,5 ms de diferencia (sonido «hueco» tipo flanger) | El CUE se retrasa lo mismo que el limitador del máster (comprobado: impulso alineado a la muestra) |
| Actualizaciones | El script de instalación quitaba la barra final de la ruta con `TrimEnd('')` (no hacía nada) | `TrimEnd('\')` |
| Actualizaciones | El paquete de GitHub Actions solo llevaba el .exe y el README (sin DLL de ONNX Runtime, FFmpeg, licencias ni la herramienta de consola) | El workflow usa `packaging/empaquetar.ps1`, publica `SHA256SUMS.txt` y comprueba que la etiqueta coincide con la versión; el paquete incluye `AudioMasterToolCLI.exe` y los manuales |
| Medidor de sonoridad | El pico real (x4, 48 coeficientes, como el anexo de BS.1770) podía quedarse hasta ~0,7 dB corto frente a otros medidores | Interpolador x8 de 128 coeficientes (Kaiser β 8); afecta a Masterizar, exportación del estudio, editor y mesa de DJ |
| Exportación del estudio | Cortaba siempre a los 3 s del final: colas de reverb largas cortadas y silencio de sobra en las secas | Sigue hasta que la mezcla queda a -90 dBFS durante medio segundo (máx. 20 s) |
| Exportación del estudio (normalizar) | El limitador mira muestras: el pico real del archivo podía pasar del techo pedido | Si pasa, se repite la última pasada con el techo más bajo (hasta 3 intentos) |
| Analizar / DJ | El tempo salía con la resolución de las tramas (10 ms): 95,5 BPM en una canción de 96 | Recta ajustada a todos los pulsos cuando el tempo es estable (96,0) |
| Compilación (Linux) | sfizz no compilaba con GCC (literales hexadecimales en C++14) y el LTO de GCC rompía el dibujo del texto de JUCE 8 | sfizz en C++17; LTO solo con MSVC (en Windows no cambia nada) |
| Diálogos de archivo (Linux) | «Open», «file:»... en inglés | Traducidos |

### Lo que faltaba en la mesa de DJ (añadido)

- **Efectos por plato** después del fader: eco y eco ping-pong al tempo de la canción (1/4 a 2 pulsos), reverb,
  flanger, phaser y lo-fi. Eco y reverb van «en envío»: la cola sigue al bajar la cantidad o cerrar el canal
  (para salir de un tema). Sin reservas de memoria en el hilo de audio.
- **CUE de club**: parado en el punto CUE, suena mientras se mantiene; con PLAY mientras se mantiene, sigue.
- **Bucles** de 1/16 a 64 pulsos con ½ y ×2 desde el mismo inicio.
- **Memorias pegadas al pulso** (como el CUE) y, parado, saltar a una memoria la hace CUE.
- **Corregir el tempo y la rejilla** (clic derecho en la onda): pulso 1 aquí, ×2, ÷2, ×3/2, ×2/3, volver a analizar.
  El análisis automático puede contar 2 de cada 3 pulsos con ritmos de puntillo.
- **Datos guardados por canción** (`dj-canciones.xml` junto a los ajustes): tempo, rejilla, tonalidad, sonoridad,
  CUE y memorias. Cargar una canción ya analizada es instantáneo.
- **Rueda Camelot** en la lista, en verde lo que encaja en tempo (±6 %, también doble y mitad) y tonalidad con lo
  que suena; orden por BPM o tonalidad; **Analizar todo** en segundo plano (un hilo aparte que no frena la carga).
- **Ganancia automática** por LUFS (-14) al cargar.
- **Lista de temas** de la grabación (.txt y .cue) y **Pulir la grabación** a -14 o -9 LUFS con pico real
  ≤ -1 dBTP, leyendo y escribiendo por trozos (sirve para sesiones de horas, que no caben en Masterizar).
- MIDI: bucle ½ / ×2, cantidad de efecto y cambiar de efecto; CUE con pulsar y soltar.

### Seguridad y fiabilidad

- **Protección de salida**: un NaN o infinito (por ejemplo, de un plugin roto) sale como silencio y nada pasa de
  0 dBFS; la barra de estado avisa de que satura y de los cortes de audio (búfer corto).
- **Actualización sola**: comprobación diaria, descarga en segundo plano, huella SHA-256 y instalación al cerrar
  el programa (sin reabrirlo); con fallo, vuelta atrás. Las versiones ya instaladas se borran al arrancar.

## Segundo repaso (pulido)

| Dónde | Problema | Arreglo |
|---|---|---|
| Barra lateral | Con la ventana a menos de ~800 px de alto (portátil de 1366×768), «Ajustes de audio», «Acerca de» y «Ayuda» desaparecían de la barra | Las filas bajan hasta 24 px y, si aun así no caben, la barra se desplaza con la rueda |
| Inicio | En tarjetas estrechas la descripción se cortaba con «...» | Se usa la letra más grande que quepa entera |
| Estudio | Con poca altura, la pedalera se comía media pantalla y solo se veían dos pistas | La pedalera ocupa como mucho el 42 % (mín. 230 px) |
| Estudio | Con la pista armada, el medidor enseñaba la salida (después del fader): con el fader bajo, una entrada saturada pasaba desapercibida | Armada, el medidor enseña la entrada (lo que se graba) y deja una marca roja 3 s si llega a 0 dBFS |
| Mesa de DJ | En portátiles, los faders de canal se quedaban casi sin recorrido; con la ventana estrecha los botones de bucle salían como «…», el buscador desaparecía y los avisos se quedaban sin sitio | Mezclador apretado para pantallas bajas, fila de bucles «Bucle 4 · ½ · ×2 · ×» en platos estrechos y los avisos en su propia línea |
| Mesa de DJ | Ordenar por BPM o tonalidad miraba el disco en cada comparación (lento con miles de canciones) | Se calcula una vez por archivo |
| Mesa de DJ (nuevo) | Faltaba cambiar el tono para mezclar en tonalidades compatibles | Tono ±6 semitonos sin cambiar el tempo e «Igualar la tonalidad con el otro plato» (hasta ±3: más se nota artificial); el código Camelot del plato y la lista lo tienen en cuenta |

## v0.24.0: compilación en Windows y la mesa de DJ «que haga de DJ»

| Dónde | Problema o petición | Arreglo |
|---|---|---|
| Acerca de | No compilaba con MSVC: una lambda usaba `askAndInstall` (otra lambda local) sin capturarla. GCC y Clang lo aceptan; MSVC no | Se captura por copia |
| Composición, Estudio | Avisos C4458 de MSVC: variables locales con el mismo nombre que un miembro (`sevenths`, `key`, `scales`, `track`, `playhead`) | Renombradas |
| Mesa de DJ | Faltaban los platos giratorios de los programas de DJ | Plato con disco que gira con la canción, aro de progreso que parpadea en los últimos 30 s, marcas de CUE y memorias, scratch (también parado para buscar) y empujón en el borde; jog y sensor de tacto asignables por MIDI |
| Mesa de DJ | Faltaban efectos preparados «que queden bien» | Florituras: freno, rebobinar, eco de salida, redoble (con vuelta a donde iría la canción), barrido y subida; al tempo y en el compás; cancelables |
| Mesa de DJ | Faltaba un botón que hiciera la transición | MEZCLAR (tecla T): tempo, arranque en fase y en compás y 6 estilos; fundido si los tempos están a más de un 12 %; Auto DJ que mezcla toda la lista |
| Mesa de DJ | Con el disco parado en modo vinilo quedaba la muestra fija en la salida (continua) | La señal se atenúa por debajo del 10 % de velocidad |
| Mesa de DJ | Los bucles de menos de 50 ms se marcaban como puestos pero el reproductor no los hacía | `setBeatLoop` los rechaza; el redoble sube a 1/4 de pulso si 1/8 no llega |
| Mesa de DJ | Con la fila de la mezcla, a los faders de canal les quedaba poco recorrido | Corte rápido, limitador, ganancia automática y salida de auriculares van en el menú «Opciones» |
| Pruebas | El motor de la mesa se probaba con un arnés fuera del repositorio | `amt_dj_tests` (CMake/CTest): efectos y colas, auriculares alineados, grabación, freno, rebobinado, scratch y ganancia de actuación |

## v0.24.0 (2.ª parte): licencia, créditos, manuales y Aprender

| Dónde | Cambio |
|---|---|
| Licencia | `LICENSE` pasa a la **GNU AGPL v3** (texto oficial, 661 líneas); antes era GPLv3, incompatible con usar JUCE bajo AGPLv3. `LICENCIAS-TERCEROS.txt` incluía como licencia de JUCE el propio LICENSE del proyecto: ahora incluye el `LICENSE.md` de JUCE |
| Créditos | `CREDITOS.md`: proyecto, bibliotecas incluidas, programas y modelos aparte, tipografías, los 43 elementos de la biblioteca descargable (sacados del catálogo del código), algoritmos y estándares. Va junto al programa y en *Acerca de → Licencias y créditos* (visor dentro del programa) |
| Aprender (nuevo) | Página con un curso de autoproducción: 39 lecciones en 10 bloques, buscador, progreso guardado (`learn.learned`) y prácticas «> herramienta \| texto» con botón; prueba que comprueba que cada práctica abre una herramienta o un tema de ayuda que existe |
| Manual | Capítulos nuevos: «Qué puedes hacer» (recetas), «Pedales y presets» (los 21 pedales con mandos, rangos y valores iniciales reales, exportados con `--export-pedals`, y los 50 presets con su cadena) y el curso completo con enlaces a cada herramienta |
| Folleto | 10 páginas: nueva de pedales y presets y nueva de Aprender; números de página automáticos |

## v0.25.0: componer canciones con una IA

| Área | Cambio |
|---|---|
| Servidor MCP | 19 herramientas nuevas para hacer una canción entera en un proyecto del Estudio (27 en total): `create_project`, `get_project`, `set_project`, `add_track`, `set_track`, `remove_track`, `write_chords`, `write_bass`, `write_drums`, `write_notes`, `read_notes`, `copy_bars`, `clear_bars`, `set_master`, `import_audio`, `render_mix`, `list_instruments`, `list_effects`, `list_styles`. Las instrucciones del servidor explican el flujo a la IA |
| Motor sin tarjeta | El CLI usa el mismo `StudioEngine` que el programa, preparado a 48 kHz y sin dispositivo: mismo formato de proyecto, mismos instrumentos (incluidos y SoundFont/SFZ de la biblioteca, cargados de forma síncrona y solo si están en `library.xml`) y misma exportación. El proyecto queda abierto entre llamadas y se vuelve a leer si cambia en disco (huella del `project.xml`) |
| Composición (`src/compose`, C++ puro con 8 pruebas) | Notas escritas (C4 = 60, español e inglés, alteraciones dobles), cifrados (23 tipos, sinónimos, barras, español), progresiones con barras de compás, pulsos, `%` y `N.C.`; acompañamiento en 8 estilos con enlace de voces (inversión más cercana a la anterior dentro de ±14 semitonos del centro), rasgueo con separación de 12 ms entre cuerdas, bajo en 7 estilos (el caminante mantiene el registro y se acerca por semitono), batería con los 42 ritmos de fábrica o patrones propios, redoble y platillo, humanizar con semilla |
| Tempo | `set_project` con tempo nuevo mueve y estira las tomas MIDI para que sigan en sus compases; se niega si hay audio (se descolocaría) |
| Estudio | Si otro programa cambia el proyecto abierto, se vuelve a cargar solo (cada segundo, nunca mientras suena, graba o exporta); con cambios sin guardar pregunta |
| Exportar normalizado (error corregido) | Con platillos sintetizados el pico real quedaba por encima del techo (-0,4 dBTP con techo -1): el pico estaba donde el limitador no actúa y bajar el techo no lo arreglaba. Ahora, tras un primer ajuste del techo, se baja la ganancia, que siempre lo arregla |
| Pruebas | `tests/cli/compose_e2e.py` compone, mezcla, exporta y comprueba con `analyze_audio` que el tempo y la tonalidad son los escritos; GitHub Actions la pasa en Windows. Con GeneralUser GS, una canción de 37 compases (5 pistas) se compone en 21 s y el análisis da 92 BPM, Do mayor y los acordes escritos |
| Documentación | Ayuda «Usar con una IA» ampliada, README, lección 9.2 «Componer con una IA» (40 lecciones), receta en el manual y folleto |

## Pendiente (recomendado, de mayor a menor importancia)

1. **Repositorio público.** Las actualizaciones consultan GitHub sin cuenta: con `ccorderodev/AudioMasterTool`
   privado, el programa dirá que no hay versiones. Hay que hacerlo público (o, si no, montar un repositorio
   público solo para las versiones y apuntar `AMT_UPDATE_REPOSITORY` a él).
2. **Voces para la IA.** Las herramientas de composición no generan voces cantadas: la melodía queda como guía y la
   letra en `cancion.json`. Opciones a estudiar: grabar la voz encima (ya posible con `import_audio`), un sintetizador
   de voz libre que funcione en el equipo, o un servicio externo (con su licencia y privacidad).
3. **Probar en Windows** lo que aquí no se puede: ASIO con interfaz real y salidas 3-4 en la mesa de DJ,
   controladores MIDI físicos, VST3, el separador con el modelo real y DirectML, y la actualización completa
   publicando una versión de prueba.
4. **Estudio**: falta automatización de volumen y panorama, envíos a buses (una reverb para varias pistas) y
   exportar pistas por separado (stems). El panorama es de balance (con fuentes mono, a un lado suena 3 dB más bajo
   que en el centro); una ley de potencia constante para pistas mono sería más correcta, pero cambiaría el
   volumen de los proyectos ya hechos.
5. **Duración máxima de 20 minutos** al abrir archivos en Práctica, Analizar, Masterizar y Editor (todo en memoria).
   Masterizar y el editor podrían trabajar por trozos para archivos largos.
6. **Mesa de DJ**: luces de los controladores, resolución del jog por controlador (ahora 256 pasos por vuelta),
   SYNC continuo (ahora es de una vez), 4 canales y sampler. La mezcla automática se ha probado con el reloj real
   en Linux; falta oírla en Windows con música de verdad.
7. **Caja de ritmos**: «humanizar» (pequeñas variaciones de tiempo y fuerza para que no suene a máquina; las
   herramientas de la IA ya lo tienen). **Composición con IA**: un solo tempo por canción (sin cambios de tempo ni de
   compás a mitad), los plugins VST3 solo desde el programa y la cola de reverb de la exportación llega hasta -90 dBFS
   (hasta 20 s de casi silencio al final).
8. **Avisos del análisis de código de Visual Studio** (C26820 «auto hace una copia», C26494 «variable sin
   inicializar»): son sugerencias del analizador, no errores; se han revisado con clang-tidy (mismas reglas) y se
   han corregido los casos que encontró.
