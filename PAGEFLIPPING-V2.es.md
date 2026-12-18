# Software Pageflipping v2 para Windows x64

La compilación de la rama `feature/pageflipping-gpu` utiliza la GPU seleccionada en Vulkan tanto para el juego como para la presentación de Windows. La [v1 probada con el BenQ X3000i](https://github.com/SirSotan/rpcs3/tree/pageflipping-v1-benq) sigue disponible por separado. La guía de [configuración y comprobación con gafas](PAGEFLIPPING.es.md) se aplica a ambas. La descripción de las copias de memoria de esa guía corresponde a la v1 y a la ruta de respaldo de la v2.

## Uso y comprobación

1. Abre el ejecutable de la carpeta de la v2. Si se ofrece una actualización oficial, omítela para conservar esta modificación.
2. En la configuración personalizada de cada juego, mantén Vulkan, 1280×720 de resolución base, 3D activado y **Software Pageflipping (Frame Sequential)**. Conserva la inversión que te funcionaba en ese juego. La resolución base de la PS3 y la salida de Windows son independientes.
3. En Windows, usa 1920×1080 a 120 Hz fijos si tu equipo admite esa entrada 3D. Comprueba los marcadores L/R al entrar en la partida, tras una pausa y después de alternar entre ventana y pantalla completa.
4. Busca **Pageflip:** en el registro mientras juegas. **GPU sharing enabled** indica que se han importado las tres texturas. **Using CPU readback fallback** indica que se utiliza la transferencia de la v1. **DXGI failed** indica que el presentador ha comunicado un fallo. La siguiente recreación pasa al modo de respaldo.
5. Para comparar, elige la misma escena, escala interna, límite de FPS y resolución en ambas versiones. Calienta las cachés con una primera pasada. Repite 60 segundos de conducción o de juego tres veces por versión. Anota FPS del juego, tirones y errores de fase por separado. Llegar a 600 presentaciones cada cinco segundos es compatible con distintos FPS de emulación. Un límite de 60 FPS puede ocultar mejoras.
6. Si necesitas volver, cierra la v2 y abre la instalación original. Las carpetas de partidas independientes no sincronizan los progresos posteriores. Evita mezclar archivos de ambas instalaciones.

## Cambios técnicos

Se comprueban las extensiones de memoria externa Win32 y mutex con clave, el identificador de adaptador LUID, la importación BGRA y el tipo de memoria local del dispositivo. No se requiere OpenXR. Cada textura compartida D3D11 contiene un par a resolución de ventana, con la vista izquierda arriba. Se dedica una asignación de memoria Vulkan a cada textura. Los identificadores NT se cierran tras importarlos.

Vulkan adquiere la clave 0 al empezar el par y libera la clave 1 al terminar. Las barreras de imagen transfieren la propiedad entre la cola gráfica y el propietario externo. Los datos del envío viajan por valor en el paquete RSX, y la estructura de [sincronización de Vulkan](https://docs.vulkan.org/refpages/latest/refpages/source/VkWin32KeyedMutexAcquireReleaseInfoKHR.html) se construye al enviar a la cola. La v2 conserva la sincronización normal de los recursos de RPCS3 y elimina la espera explícita de lectura en CPU de cada par en la ruta rápida.

Al inicio del ciclo, el hilo de DXGI comprueba la clave 1 sin bloquearse. Conserva la generación más reciente disponible, copia sus dos vistas a texturas privadas de GPU y devuelve la clave 0. Si se llenan las tres ranuras, descarta una actualización completa. Si no hay novedades, sigue alternando las vistas anteriores. El reloj de la v1 permanece intacto. Los marcadores opcionales solo suben un rectángulo de 40 × 56 por ojo. Siguen existiendo copias dentro de la GPU.

## Prueba aislada

En una consola de desarrollo MSVC, desde la raíz del código fuente, ejecuta `cl /std:c++20 /EHsc /I3rdparty\libsdl-org\SDL\src\video\khronos tests\pageflip_gpu.cpp user32.lib` y luego `.\pageflip_gpu.exe`. Se requiere un controlador Vulkan con compatibilidad de memoria externa Win32 y mutex con clave. La prueba usa el cargador Vulkan del sistema. Con el parámetro `--window` abre además una ventana gris durante unos 11 segundos y exige dos informes de presentación. La pantalla debe estar activa.

Se validaron localmente 60 secuencias por resolución a 1280×720 y 1920×1080 en una RTX 5080, leyendo muestras de píxeles de ambas vistas y comprobando la transición a mono, la marca de inversión, la saturación y el orden de las actualizaciones. También se completaron 300 intercambios asíncronos por resolución. Las lecturas de comprobación pertenecen al ensayo. Estos resultados no miden los FPS del juego ni la sincronización óptica de las gafas.
