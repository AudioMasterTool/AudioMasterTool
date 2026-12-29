#!/usr/bin/env python3
"""
Genera resources/exchange/aaf-plantilla.bin.gz: lo que es igual en todos los AAF (el diccionario de clases y tipos y las
definiciones de efectos), para que src/exchange/AafWriter.cpp solo tenga que añadir las pistas y el audio.

Hace falta pyaaf2 (MIT): pip install pyaaf2. Solo hay que volver a ejecutarlo si cambia lo que se define aquí.
Formato: "AMTAAF01" y, por cada entrada, padre (int32, -1 la raíz), tipo (1 carpeta, 2 datos), clase (16 bytes), nombre
(int32 y UTF-8) y datos (int32 y bytes).
"""
import gzip
import pathlib
import struct
import tempfile

import aaf2
from aaf2.auid import AUID
from aaf2.rational import AAFRational

SOUND = 'sound'


def sample(path):
    """Un AAF con al menos un uso de cada definición: así su tabla de referencias trae todas las que hacen falta."""
    with aaf2.open(path, 'w') as f:
        d = f.dictionary
        rational = d.lookup_typedef('Rational')
        amplitude = f.create.ParameterDef('e4962321-2267-11d3-8a4c-0050040ef7d2', 'ParameterDef_Amplitude', 'Amplitude', rational)
        pan = f.create.ParameterDef('e4962322-2267-11d3-8a4c-0050040ef7d2', 'ParameterDef_Pan', 'Pan', rational)
        for p in (amplitude, pan):
            d.register_def(p)

        def operation(auid, name, inputs, parameter):
            o = f.create.OperationDef(auid, name)
            o.media_kind = SOUND
            o['NumberInputs'].value = inputs
            if parameter is not None:
                o.parameters.append(parameter)
            d.register_def(o)
            return o

        gain = operation('9d2ea894-0968-11d3-8a38-0050040ef7d2', 'Mono Audio Gain', 1, amplitude)
        operation('9d2ea893-0968-11d3-8a38-0050040ef7d2', 'Mono Audio Pan', 1, pan)
        operation('0c3bea41-fc05-11d2-8a29-0050040ef7d2', 'Mono Audio Dissolve', 2, None)
        linear = f.create.InterpolationDef(AUID('5b6c85a4-0ede-11d3-80a9-006008143e6f'), 'LinearInterp', 'Linear')
        d.register_def(linear)

        mob = f.create.CompositionMob('x')
        f.content.mobs.append(mob)
        slot = mob.create_sound_slot(48000)
        group = f.create.OperationGroup(gain, 10)
        group.media_kind = SOUND
        curve = f.create.VaryingValue(amplitude, linear)
        curve.add_keyframe(AAFRational(0), AAFRational(1))
        group.parameters.append(curve)
        group.segments.append(f.create.Filler(SOUND, 10))
        slot.segment = group


def main():
    out = pathlib.Path(__file__).resolve().parents[2] / 'resources' / 'exchange' / 'aaf-plantilla.bin.gz'
    with tempfile.TemporaryDirectory() as folder:
        path = pathlib.Path(folder) / 'a.aaf'
        sample(str(path))
        entries, index = [], {}
        with aaf2.open(str(path)) as f:
            for root, _, streams in f.cfb.walk():
                name = root.path()
                keep = name == '/' or name.startswith('/MetaDictionary-1') or name == '/Header-2' or name.startswith('/Header-2/Dictionary-3b04')
                if not keep:
                    continue
                parent = -1 if name == '/' else index[name.rsplit('/', 1)[0] or '/']
                index[name] = len(entries)
                entries.append((parent, 1, bytes(root.class_id.bytes_le), root.name, b''))
                if name == '/Header-2':
                    continue                        # sus propiedades llevan fecha: las escribe el programa
                for s in streams:
                    entries.append((index[name], 2, bytes(16), s.name, s.open('r').read()))
    raw = bytearray(b'AMTAAF01')
    for parent, kind, clsid, name, data in entries:
        n = name.encode('utf-8')
        raw += struct.pack('<iB', parent, kind) + clsid + struct.pack('<i', len(n)) + n + struct.pack('<i', len(data)) + data
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_bytes(gzip.compress(bytes(raw), 9, mtime=0))
    print(out, len(entries), 'entradas,', len(raw), 'bytes,', out.stat().st_size, 'comprimidos')


if __name__ == '__main__':
    main()
