# Firma del instalador (aviso «Windows protegió su PC»)

Hay dos firmas distintas. Esta es la de **Windows** (Authenticode), la que mira SmartScreen. La otra, la de las
actualizaciones, está en [FIRMA-ACTUALIZACIONES.md](FIRMA-ACTUALIZACIONES.md) y la comprueba el propio programa.

## Qué se puede esperar

- El aviso pasa de «editor desconocido» a un nombre verificado, y las versiones siguientes heredan la reputación.
- **No desaparece el primer día.** SmartScreen confía según las descargas de cada editor, también con certificados caros
  (desde 2024 los EV ya no se saltan el aviso).

## Opciones (diciembre de 2026)

| Opción | Coste | ¿Sirve aquí? |
|---|---|---|
| **SignPath Foundation** | Gratis para software libre | Sí: es la que está preparada. El editor que se ve es «SignPath Foundation» |
| Azure Artifact Signing (Microsoft) | Unos 10 $ al mes | Los particulares, solo en EE. UU. y Canadá. En la UE, organizaciones |
| Certificado OV de una autoridad | Desde unos 100 $ al año | Sí, a nombre de una persona, pero la clave va en un dispositivo o en su nube: habría que cambiar el workflow |

## Pasos con SignPath (los hace el dueño del repositorio)

1. **Comprobar las condiciones** en <https://signpath.org/terms>. Lo que ya cumple el proyecto: licencia AGPLv3, código y
   compilación públicos, compilado en GitHub Actions, desinstalador y [política de firma](../POLITICA-DE-FIRMA.md) enlazada.
   Lo que falta por tu parte:
   - Verificación en dos pasos en GitHub (y luego en SignPath) para todos los miembros de la organización.
   - Piden una reputación comprobable del proyecto. Es nuevo: pueden decir que no todavía. Se puede volver a pedir.
   - Consúltales por `DirectML.dll` y el runtime de Visual C++: son de Microsoft y no son software libre. Van sin firmar por
     nosotros, como bibliotecas del sistema.
2. **Pedir la plaza** en <https://signpath.org/apply>.
3. Cuando la den, en SignPath: proyecto con el repositorio, la política `release-signing` y **dos configuraciones de artefacto**
   llamadas `programa` e `instalador`, con el contenido de [`firma/programa.xml`](firma/programa.xml) y
   [`firma/instalador.xml`](firma/instalador.xml). Crear un usuario de CI con permiso para enviar peticiones.
4. En GitHub, *Settings → Secrets and variables → Actions*:
   - Secreto `SIGNPATH_API_TOKEN`: el del usuario de CI. No lo pegues en ningún chat ni archivo.
   - Variables `SIGNPATH_ORGANIZATION_ID` y `SIGNPATH_PROJECT_SLUG`.

Desde entonces, al crear una etiqueta `vX.Y.Z` el workflow firma los dos ejecutables, crea el paquete y el instalador con ellos y
firma el instalador. **Hay que aprobar cada petición en SignPath** (dos por versión; espera hasta 90 minutos cada una). Si algo no
se firma o la firma no es válida, la versión no se publica. Sin esas variables, todo sigue como hasta ahora.

## Comprobarlo

```
Get-AuthenticodeSignature .\AudioMasterTool-Setup.exe | Format-List Status, SignerCertificate, TimeStamperCertificate
```

El desinstalador que crea Inno Setup queda sin firmar: se genera dentro del instalador y SignPath no llega a él.
