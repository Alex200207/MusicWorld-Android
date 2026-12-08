"""Comprueba el PXO y el logotipo utilizados por la aplicación.

Solo utiliza la biblioteca estándar. Los hashes identifican la imagen concreta
que admite el cargador nativo; no verifican el comportamiento del juego.
La raíz se resuelve desde este archivo, no desde el directorio de ejecución.
"""
import hashlib
from pathlib import Path

root = Path(__file__).resolve().parent.parent
required = {
    'app/src/main/assets/original/MusicWorld.decoded.pxo': '8c197796addd4d73e1f628c4304649f324c604355d5de776784e416a37d39281',
    'app/src/main/res/drawable-nodpi/music_world_logo.png': 'f7d1131521dff36c86c630678c9826de1a5a2d3e0f135df1769d328458c1644e',
}
for name, expected in required.items():
    if hashlib.sha256((root / name).read_bytes()).hexdigest() != expected:
        raise ValueError('Changed or missing resource: ' + name)
print('PASS: original PXO and original Music World launcher artwork')
