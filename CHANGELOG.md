# Changelog

## Unreleased

### Cambiado

- Los consumidores de texto y KeyValues compilan con `<websocket>` y funcionan sin
  instalar sm-ext-json. Al recompilar plugins que usan la API JSON, añade
  `#include <json>` antes de `#include <websocket>`. Se conservan los natives
  y los valores de los modos para los plugins ya compilados.

### Corregido

- Las operaciones JSON verifican la versión de la interfaz nativa del proveedor
  antes de usarla. La versión compatible es `IJsonManager` v3 (sm-ext-json 1.1.5f).

### Desarrollo

- Compilación, empaquetado y verificación mediante Make para Linux y Windows.
  Cada instalador contiene la extensión x86 y x64, la API SourcePawn y los
  avisos de las bibliotecas distribuidas.
