# Firma de las actualizaciones

El programa comprueba cada actualización con su huella SHA-256. La huella solo demuestra que el archivo llegó
entero: si alguien consiguiera publicar una versión en el repositorio, la publicaría con su propia huella. La
**firma** (Ed25519) demuestra además que el paquete lo publicó quien tiene la clave privada.

Mientras no exista `packaging/clave-actualizaciones.pub`, todo funciona como antes (solo huella). En cuanto ese
archivo está en el repositorio, **el programa que se compile solo instalará actualizaciones firmadas con esa clave**.

## Activarla (una sola vez)

1. Compila el programa o descarga la versión que incluye este archivo, y en una consola (PowerShell) ejecuta:

   ```
   & "C:\ruta\a\AudioMasterToolCLI.exe" release-keys "C:\una\carpeta\vacía"
   ```

   Crea dos archivos: `clave-actualizaciones.pub` (pública) y `clave-actualizaciones-PRIVADA.txt` (secreta).

2. En GitHub: *Settings → Secrets and variables → Actions → New repository secret*. Nombre:
   `AMT_UPDATE_SIGNING_KEY`. Valor: el texto de `clave-actualizaciones-PRIVADA.txt` (128 cifras).

3. Copia `clave-actualizaciones.pub` a la carpeta `packaging/` del repositorio y súbelo en un pull request.

4. **Borra** `clave-actualizaciones-PRIVADA.txt` de tu equipo cuando esté en el secreto (o guárdalo en un sitio
   seguro y sin conexión, por ejemplo un gestor de contraseñas). Nunca lo subas al repositorio ni lo mandes por
   correo o chat.

Desde ese momento, al crear una etiqueta `vX.Y.Z`, GitHub Actions firma el paquete y publica
`AudioMasterTool-windows-x64.zip.sig` con él. Si falta el secreto, la publicación falla en vez de sacar una
versión sin firmar que nadie podría instalar.

## Si pierdes la clave privada

Crea un par nuevo y sustituye `clave-actualizaciones.pub`. Los programas ya instalados tienen la clave antigua y
no aceptarán las versiones nuevas: hay que instalar esa versión a mano (instalador o zip) una vez; a partir de ahí
se actualizan solos con la clave nueva.

## Cómo se firma

Se firma la línea `AudioMasterTool AudioMasterTool-windows-x64.zip sha256:<huella del paquete>` (código en
`src/update/Signature.cpp`, con [Monocypher](https://monocypher.org)). La firma está en el `.sig` en hexadecimal.
