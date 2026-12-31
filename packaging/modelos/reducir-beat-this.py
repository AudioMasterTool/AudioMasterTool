#!/usr/bin/env python3
"""Genera resources/models/beat-this-int8.onnx a partir del modelo original en ONNX.

Beat This (Foscarin, Schlüter y Widmer, ISMIR 2024), pesos «final0», licencia MIT.
El original (82 MB, float32) es la exportación de https://github.com/shiwano/beat-this-onnx
(etiqueta final0). Aquí solo se pasan a 8 bits los pesos de las multiplicaciones de matrices
(23 MB); el cálculo sigue en float32.

    pip install onnx onnxruntime
    python reducir-beat-this.py beat-this-final0.onnx beat-this-int8.onnx

La huella del resultado depende de la versión de onnxruntime (la del repositorio: 1.29.0).
"""
import hashlib
import sys

from onnxruntime.quantization import QuantType, quantize_dynamic

ORIGINAL_SHA256 = "19f9357b4cdc98920affa3d4ac2bb064d035b59d1ff39cec0fcedce8f5a681f6"


def main() -> int:
    if len(sys.argv) != 3:
        print(__doc__)
        return 2
    source, target = sys.argv[1:]
    with open(source, "rb") as f:
        found = hashlib.sha256(f.read()).hexdigest()
    if found != ORIGINAL_SHA256:
        print(f"{source} no es el archivo esperado (SHA-256 {found}).", file=sys.stderr)
        return 1
    quantize_dynamic(source, target, weight_type=QuantType.QInt8, op_types_to_quantize=["MatMul"], per_channel=True)
    with open(target, "rb") as f:
        print("SHA-256", hashlib.sha256(f.read()).hexdigest())
    return 0


if __name__ == "__main__":
    sys.exit(main())
