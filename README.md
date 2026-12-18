# SourceMod WebSocket Extension

Extensión de SourceMod para abrir clientes y servidores WebSocket, intercambiar
texto y JSON y enviar solicitudes HTTP/HTTPS desde SourcePawn. Admite WSS/TLS,
compresión permessage-deflate y proxies HTTP/SOCKS5.

## Instalación

Descarga el ZIP correspondiente al sistema y a la versión de SourceMod desde
las [releases del fork](https://github.com/AoC-Gamers/sm-ext-websocket/releases).
El canal de desarrollo usa `channel/develop` y el estable `channel/latest`.
Por ejemplo, el ZIP estable para Linux y SourceMod 1.12 se llama
`sm-ext-websocket-sm1.12-latest-linux.zip`.

Extrae su árbol `addons/` en el directorio del juego. Cada ZIP incluye
`websocket.ext` para x86 y x64 en las rutas que carga SourceMod.

- En Linux, instala las bibliotecas de ejecución de OpenSSL 3 para la arquitectura
  del servidor. En Windows, el binario enlaza OpenSSL de forma estática.
- Para utilizar operaciones JSON, instala la extensión
  [sm-ext-json](https://github.com/ProjectSky/sm-ext-json/releases). Se admiten
  1.1.5f (interfaz nativa v3) y 1.1.6 (v4). En esos plugins, incluye `<json>` **antes** de `<websocket>` para habilitar los
  callbacks y métodos JSON. Los plugins de texto, binario o KeyValues incluyen
  solo `<websocket>` y pueden compilar y ejecutarse sin el proveedor JSON.
- Durante la hibernación, un plugin puede llamar a `server.DispatchPending()`
  desde el hilo principal, por ejemplo en `L4D2_OnHibernationPulse` de
  [Hibernation Manager](https://github.com/AoC-Gamers/L4D2-Hibernation-Manager).
  Cada llamada procesa hasta diez eventos en orden de llegada para ese servidor
  y devuelve la cantidad procesada. Una llamada anidada devuelve cero.
  La extensión sigue procesando los demás eventos al reanudarse los frames.
  El método por sí solo deja al motor en su estado actual.

## API y desarrollo

Los plugins consumen `#include <websocket>`. Los includes públicos están bajo
`addons/sourcemod/scripting/include/`. El repositorio conserva ejemplos de
cliente, servidor, WSS y HTTP en `tests/examples/`.

Desde un clon, ejecuta `make help` para consultar los targets. La guía de
compilación y la matriz de plataformas están en
[docs/build](https://github.com/AoC-Gamers/sm-ext-websocket/tree/develop/docs/build).
El fork deriva de [ProjectSky/sm-ext-websocket](https://github.com/ProjectSky/sm-ext-websocket).
