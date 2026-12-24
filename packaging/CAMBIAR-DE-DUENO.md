# Pasar el repositorio a otro dueño u organización

El programa busca las actualizaciones en el repositorio de GitHub que dice `AMT_UPDATE_REPOSITORY` en
`CMakeLists.txt` (hoy `AudioMasterTool/AudioMasterTool`; hasta la v0.35.0, `ccorderodev/AudioMasterTool`). Desde ahí salen también el enlace de «Informar de un error»,
la web del instalador y la de las propiedades del programa: con los paquetes de la biblioteca, es lo único que hay que cambiar en el código.

## Pasos

1. En GitHub: *Settings → General → Danger Zone → Transfer ownership* y elige la cuenta u organización nueva.
   GitHub redirige las direcciones antiguas del repositorio a la nueva, así que los programas ya instalados siguen
   encontrando las actualizaciones. **No crees después otro repositorio con el nombre antiguo** en la cuenta de
   antes: rompería esa redirección.
2. En `CMakeLists.txt`, cambia `AMT_UPDATE_REPOSITORY` a `cuenta-nueva/AudioMasterTool` y súbelo en un pull request.
   La primera versión que publiques después ya apunta a la dirección nueva.
   Haz lo mismo con `packsUrl` y `packsPage` en `src/library/ContentCatalog.cpp` (los paquetes de instrumentos del
   proyecto, ver `PUBLICAR-BIBLIOTECA.md`): mientras dure la redirección siguen bajando de la dirección antigua.
3. En el repositorio nuevo, comprueba en *Settings → Secrets and variables → Actions* que sigue el secreto
   `AMT_UPDATE_SIGNING_KEY` (si usas la firma de actualizaciones) y en *Actions* que los flujos de trabajo están
   activados. Si falta el secreto, vuelve a crearlo con la misma clave privada: **no crees claves nuevas**, o los
   programas instalados no aceptarían las versiones siguientes (ver `FIRMA-ACTUALIZACIONES.md`).
4. Revisa los enlaces de `README.md`, `README.es.md`, `CREDITS.md` y `CREDITOS.md` (llevan la dirección del
   repositorio) y los avisos de copyright si cambia el titular (`AMT_COPYRIGHT` en `CMakeLists.txt` y
   `packaging/instalador.iss`).

No cambies el `AppId` de `packaging/instalador.iss`: con él, la versión nueva se instala encima de la anterior.
