# Compilación y distribución

Se necesitan Git, Python 3.9 o superior y GNU Make. En Debian/Ubuntu prepara un
compilador C++17 multilib, binutils y las cabeceras y bibliotecas OpenSSL de
ambas arquitecturas (`g++-multilib libssl-dev libssl-dev:i386` con i386
habilitado). En Windows usa Visual Studio con MSVC para x86 y x64 y el Windows
SDK. Las bibliotecas OpenSSL de Windows están en `third_party/openssl/`.

Desde la raíz, para Linux:

```sh
make deps-exts-linux SM=sm1.12
make build-exts-linux SM=sm1.12
make test
make package-exts-linux SM=sm1.12
make validate-artifact-linux SM=sm1.12
make release-linux SM=sm1.12
```

Para Windows usa el sufijo `windows`. Cambia `SM` a `sm1.13` para la segunda
variante. Cada compilación produce los módulos x86 y x64. `JOBS` controla
el paralelismo de AMBuild. Las fases son explícitas y la compilación es offline
después de preparar las dependencias.

El código nativo está en `extension/`. La entrada de SourceMod y su configuración
están en la raíz, `core/` contiene la cola de callbacks, `websocket/` el cliente
y el servidor, `http/` las solicitudes y `json/` el adaptador opcional.
Las cabeceras de las interfaces externas están en `public/`.

`make test` necesita CMake 3.20 o superior, CTest y un compilador C++17.
Ejecuta las pruebas nativas de la cola y las pruebas Python de empaquetado.

Para compilar los ejemplos de texto y KeyValues, usa `make build-test-smx` con
`SPCOMP` apuntando al compilador de la distribución SourceMod. Si indicas además
`JSON_INCLUDE` con el directorio del proveedor que contiene `json.inc`, se compilan
también los ejemplos JSON. Los SMX quedan en `.build/examples/`.

El ejemplo `websocket_keyvalues.sp` escucha en loopback en el puerto 19827.
Configura un máximo de 4096 bytes por mensaje y ocho callbacks de mensaje por conexión.
Acepta un documento KeyValues con un entero `sequence` y devuelve su sucesor.
El cliente `websocket_keyvalues_client.sp` genera los documentos con la API
KeyValues de SourceMod. Con ambos SMX cargados en un SRCDS de pruebas, el
comando de consola `ws_test_keyvalues` comprueba las respuestas 42 y 83 y
que el nombre UTF-8 de la sección `player` vuelva intacto. Los dos plugins
usan solo los includes de SourceMod y del fork.

Para probar JSON, usa `json.inc` y la extensión de la misma versión de
sm-ext-json. El cliente de ejemplo conecta al ejecutar `ws_start` y envía un
objeto con `ws_send_json`. Un servidor de eco en loopback permite verificar
la escritura y el callback de lectura. El fork usa las cabeceras nativas de
los tags `1.1.5f` y `1.1.6` y elige la ABI por la versión que expone el
proveedor en ejecución.

## Dependencias y artefactos

Las revisiones exactas de SourceMod y AMBuild se mantienen en
[`scripts/deps/versions.json`](../../scripts/deps/versions.json). El SDK selecciona
sus versiones de AMTL y SourcePawn. Git fija zlib y el fork
ProjectSky/IXWebSocket en los submódulos. Este último implementa las opciones de
proxy y el pool de conexiones usados por la extensión. Las cabeceras OpenSSL
versionadas para Windows indican 3.4.0; en Linux la versión procede del sistema.

AMBuild escribe en `.build/<sistema>/<sdk>/`. El mapa
[`package-map.json`](../../scripts/package/package-map.json) declara los includes
y documentos del instalador. El empaquetado comprueba los encabezados ELF o PE,
la arquitectura y el contenido del staging. El release local vuelve a leer los
miembros del ZIP y compara los bytes con sus fuentes antes de dejarlo en `dist/`.
Los ejemplos, SDK y herramientas de análisis están fuera del instalador.

## CI y análisis local

CI prepara las fuentes fijadas y compila las cuatro combinaciones de sistema
y SDK. Tras validar los cuatro ZIP del mismo flujo, un push a `develop` actualiza
la prerelease `channel/develop` y un push a `main` actualiza `channel/latest`.
Cada canal ofrece `sm-ext-websocket-{sm1.12,sm1.13}-{develop,latest}-{linux,windows}.zip`.
Para generar el ZIP local destinado a Docker AoC, ejecuta
`make release-linux SM=sm1.12 CHANNEL=develop` después de validar el paquete.
El resultado en `dist/channel/` contiene los mismos bytes que el ZIP versionado.

En `main` también se publican los cuatro ZIP históricos con el nombre
`sm-ext-websocket-{linux,win}-{sdk}-{sha7}.zip` bajo el tag de `SMEXT_CONF_VERSION`.
Las ejecuciones manuales y los pull requests solo validan. Los runners del proyecto
se seleccionan con `L4D2_EXT_LINUX_RUNNER` y `L4D2_EXT_WINDOWS_RUNNER`.

Para análisis local, compila Linux y ejecuta `make sonar-cppcheck` con Cppcheck
en PATH. El adaptador usa las órdenes x86 del build y las macros del compilador.
`make sonar-coverage` mide las líneas ejecutadas por las pruebas nativas (GCC
multilib y gcovr con soporte de `--sonarqube-metric line`) y de las pruebas
Python de empaquetado y análisis local (coverage.py).
`make sonar` regenera ambos informes, ejecuta Cppcheck y los envía al servidor
configurado con SonarScanner. La cobertura nativa incluye la cola de callbacks,
HTTP y el intercambio WebSocket entre dos clientes y un servidor en loopback.
La prueba WebSocket captura los argumentos entregados a SourceMod mediante
dobles de contexto, forwards y handles. Invoca los natives registrados para crear
los sockets, intercambiar documentos y consultar cabeceras y estadísticas. Verifica
el destinatario, el tamaño del mensaje en bytes y la caducidad del handle temporal.
Otro escenario comprueba la configuración del cliente y del servidor, incluidos los
tiempos de espera y los errores por reconexión deshabilitada o tipo de handle incorrecto.
La suite verifica el registro, la sustitución y la liberación de callbacks, los datos
binarios vacíos y con bytes nulos, las rutas de certificados TLS y la carga sin proveedor JSON.
En HTTP, un servidor local recibe GET, DELETE y formularios. Las pruebas comprueban
el estado, cuerpo y cabeceras de la respuesta en el callback y la liberación del handle.
Las pruebas de límites usan dos clientes en loopback y verifican los códigos de cierre,
la entrega de mensajes admitidos y la reutilización del cupo al despachar callbacks.
Después del build Linux del SDK, usa `make test-websocket-linux SM=sm1.12` o
`make test-http-linux SM=sm1.12` para repetir cada prueba por separado.
La prueba en SRCDS se ejecuta aparte de la medición de cobertura.
Copia `.env.example` a `.env` y configura el token mediante el entorno o
`.env.secret` con permisos privados. Las variables del proceso tienen prioridad.
