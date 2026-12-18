# Changelog

## 1.0.10

### Añadido

- `WebSocketServer.DispatchPending()` permite atender hasta diez eventos del servidor desde el hilo principal durante la hibernación.

## 1.0.9

### Añadido

- Canales de releases `channel/develop` y `channel/latest` con nombres de ZIP
  estables por sistema y versión de SourceMod.

### Cambiado

- Los servidores WebSocket limitan por defecto cada mensaje entrante a 64 KiB y
  cada conexión a 32 callbacks de mensaje pendientes o en ejecución. Las propiedades
  `MaxMessageBytes` y `MaxPendingMessagesPerClient` permiten ajustar cada límite
  en ejecución o desactivarlo con cero. Al superar el límite se cierra esa conexión.

- Los consumidores de texto y KeyValues compilan con `<websocket>` y funcionan sin
  instalar sm-ext-json. Al recompilar plugins que usan la API JSON, añade
  `#include <json>` antes de `#include <websocket>`. Se conservan los natives
  y los valores de los modos para los plugins ya compilados.

### Corregido

- `SendMessageToClient` devuelve el resultado del envío local, incluido el fallo
  de transporte cuando el identificador del cliente todavía existe.

- La duración de una conexión sin hora de inicio registrada devuelve cero.

- El cliente conserva el intervalo de ping al cambiar otro tiempo de espera.

- Las operaciones JSON verifican la versión de la interfaz nativa del proveedor
  antes de usarla. Se admiten `IJsonManager` v3 (sm-ext-json 1.1.5f) y v4 (1.1.6),
  con liberación de memoria según el contrato de cada versión.

### Desarrollo

- Código C++ organizado por componente y pruebas nativas para la entrega de callbacks
  por frame y el cierre de clientes y servidores WebSocket.

- Compilación, empaquetado y verificación mediante Make para Linux y Windows.
  Cada instalador contiene la extensión x86 y x64, la API SourcePawn y los
  avisos de las bibliotecas distribuidas.
