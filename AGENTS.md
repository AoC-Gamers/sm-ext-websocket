# Desarrollo de sm-ext-websocket

Lee `docs/build/README.md` para el flujo de Make, validación y distribución.
La extensión y sus cabeceras internas están en `extension/`; el include público
y sus módulos conservan el árbol instalable en `addons/sourcemod/scripting/include/`.

Conserva el ABI de SourceMod, los nombres de natives, el nombre del módulo y
la ubicación por arquitectura. El fork de IXWebSocket en `third_party/` implementa
funciones que consume el código nativo. Los ejemplos de `tests/examples/` son
consumidores de la API, independientes del instalador.

Usa los mismos targets Make en local y en CI. Actualiza el mapa de paquete si
cambia la distribución; verifica el instalador y las dos arquitecturas antes de
publicar. Distingue pruebas de compilación y pruebas en SRCDS.
