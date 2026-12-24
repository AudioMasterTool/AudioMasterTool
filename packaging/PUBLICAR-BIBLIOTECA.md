# Publicar los paquetes de instrumentos

Los paquetes MC y los ajustes no van en el código ni en el instalador: son archivos de una publicación de GitHub aparte,
con la etiqueta `biblioteca-N`. El programa los descarga de ahí y comprueba la huella SHA-256 de cada uno
(`src/library/ContentCatalog.cpp`).

## Publicar `biblioteca-1`

Tiene que estar publicada **antes** que la v0.36.0. Si no, esas descargas fallan.

1. GitHub → *Releases → Draft a new release*. Etiqueta nueva: `biblioteca-1`. Título: «Biblioteca de instrumentos 1».
2. Pega el texto de `packaging/notas/biblioteca-1.md` y arrastra los 12 archivos `.zip`.
3. Marca **Set as a pre-release**. Es imprescindible: sin esa marca, GitHub la daría como última versión del programa, y el
   enlace de descarga y las actualizaciones automáticas dejarían de funcionar.
4. *Publish release*.

La etiqueta no empieza por `v`, así que no lanza la compilación del programa.

## Cambiar o añadir un paquete

No cambies nunca los archivos de una publicación que ya existe: los programas instalados esperan esas huellas.
Crea `biblioteca-2` con lo que cambie y actualiza en `ContentCatalog.cpp` la dirección, el tamaño y la huella (`sha256sum`).

Antes de publicar un paquete, comprueba que:
- los SFZ solo usan muestras de dentro del propio paquete (nada de `../otra-biblioteca`);
- `LICENCIAS.txt` dice de dónde sale cada sonido y la licencia permite repartirlo;
- ningún archivo lleva rutas ni nombres de tu equipo.
