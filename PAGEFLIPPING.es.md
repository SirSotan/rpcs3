# RPCS3 con Software Pageflipping para Windows x64

Versión experimental para juegos con **3D nativo**. Una pantalla de 120 Hz recibe como objetivo 60 vistas por ojo y segundo. Con 30 pares del juego por segundo se espera la secuencia L0, R0, L0, R0, L1, R1, L1, R1. Los FPS del juego y el VBlank de la PS3 se mantienen independientes.

## Primera prueba

1. En [Actions del fork](https://github.com/SirSotan/rpcs3/actions/workflows/pageflipping.yml), entra en la ejecución correcta con marca verde. Inicia sesión en GitHub. En **Artifacts** descarga **RPCS3 for Windows (MSVC)**. Descomprime el ZIP y después el archivo 7z en una carpeta nueva. Conserva todos los archivos junto a rpcs3.exe. Evita mezclarlo con tu instalación habitual y rechaza actualizaciones oficiales durante la prueba.
2. En Windows, abre **Configuración → Sistema → Pantalla → Pantalla avanzada**. Selecciona la pantalla correcta y una frecuencia **fija** admitida por su entrada 3D. Empieza por 120 Hz si lo admite. Desactiva temporalmente la frecuencia variable y las mejoras de movimiento. Evita duplicar pantallas con frecuencias distintas.
3. En el proyector o monitor selecciona **Frame Sequential** y activa su sincronización de gafas según el manual. Un modo de 120 Hz en Windows por sí solo no confirma que la entrada admita 3D. En DLP-Link, el proyector debe producir la señal óptica que utilizan las gafas. Este programa no emite pulsos, ni controla emisores externos.
4. Abre rpcs3.exe. Usa el firmware oficial de PS3 y una copia de tu juego. Con el juego parado, haz clic derecho sobre él y elige **Create Custom Configuration** o **Change Custom Configuration**. Los ajustes de 3D son por juego.
5. En **GPU** elige **Vulkan**, resolución base **1280×720** y **Enable 3D Support**. Selecciona **Software Pageflipping (Frame Sequential)**. Activa **Show L/R eye markers**. Guarda, inicia el juego y activa su propio 3D. Los menús 2D pueden carecer de marcas. Usa pantalla completa con Alt+Intro. La sincronización de esta salida se solicita aunque la casilla general VSync esté desmarcada.
6. Mira por cada lente por separado. En la esquina superior izquierda debes leer **L** por la izquierda y **R** por la derecha. Si están cambiadas de forma estable, detén el juego, cambia **Invert left and right eyes**, guarda y vuelve a arrancar. Si se mezclan o cambian solas, registra el momento. Si hay parpadeos molestos, interrumpe la prueba.
7. Tras comprobar la fase, desactiva los marcadores. Reinicia el juego al entrar en este modo o salir de él. Para recuperar la salida normal, elige el modo anterior y reinicia. No modifiques el ajuste VBlank del emulador para conseguir 120 Hz.

## Cómo comprobar la estabilidad

| Prueba | Qué observar |
|---|---|
| Juego de 30 FPS a 120 Hz durante 60 s | Unas 600 presentaciones cada 5 s. La escena cambia a la velocidad del juego. Comprueba las letras al inicio y al final. |
| Pausa de 10 s y reanudación | Si la ventana sigue visible, el último par continúa alternando. El primer par nuevo debe ser coherente. |
| Escena con tirones y compilación de sombreadores | Compara las letras antes y después. Anota cualquier inversión persistente y cuándo se corrige. |
| Alt+Intro, minimizar y volver, cambiar tamaño | Debe volver la imagen. Verifica otra vez la fase tras recrear la ventana. |
| Cambiar frecuencia con el juego parado | Repite a 100 y 144 Hz solo si la entrada y las gafas lo permiten. Objetivos de 50 y 72 vistas por ojo y segundo. |
| Menú 2D, partida 3D y vuelta al menú | El menú debe verse entero en ambos ojos. Las marcas solo aparecen con una fuente estéreo. |
| Control de regresiones | Reinicia con 3D desactivado, Side-by-Side, Over-Under, Interlaced y anaglifo. Compara con la versión oficial del mismo código base. Comprueba también OpenGL sin pageflipping. |

Busca **Pageflip:** en RPCS3.log. Conserva el registro al cerrar antes del siguiente arranque. Anota versión, juego, GPU y controlador, pantalla, entrada, resolución, Hz, modo de ventana, tipo de gafas y momento de cada cambio. Si puedes, graba las lentes a alta velocidad. Una captura interna de RPCS3 no registra el obturador ni la salida final de Windows.

- **presents** cuenta llamadas aceptadas durante el intervalo en milisegundos. **updates** son imágenes o pares nuevos cargados. **repeats** cuenta ciclos que conservaron la última imagen. Las repeticiones son normales.
- **refresh gaps** estima refrescos adicionales entre muestras comparando los dos contadores. **phase corrections** cuenta cambios de paridad de la predicción. **stereo phase errors** compara la paridad enviada con el refresco atribuido por DXGI a cada identificador observado. El denominador excluye imágenes mono y presentaciones sin muestra.
- **feedback=0** indica que la última observación no era válida. La salida puede seguir alternando sin garantía de fase. Ni siquiera cero errores con feedback válido demuestra que las gafas estén sincronizadas. No hay sensor de las lentes.

## Decisiones de implementación

Base [RPCS3 253dc1f6c](https://github.com/RPCS3/rpcs3/tree/253dc1f6c), GPL v2. La [incidencia sobre soporte 3D](https://github.com/RPCS3/rpcs3/issues/5471) y el historial de los ajustes de anaglifo (431222149) son antecedentes. No se localizó un parche listo para reutilizar de salida secuencial. El [historial de Stereoscopic Player](https://www.3dtv.at/Products/Player/History_en.aspx) documenta la función, sin detallar su algoritmo.

En [sView 38d2b8c8](https://github.com/gkv311/sview/tree/38d2b8c8/StOutPageFlip), StOutPageFlip.cpp activa VSync en QUADBUFFER_SOFT. stglDrawAggressive solicita el redibujado de cada vista y hace un intercambio por vista. En esa rama no se encontró un historial de refrescos que permitiese compensar una pérdida impar. Vuzix tiene confirmaciones específicas. StOutPageFlipExt contempla línea azul, línea blanca y eDimensional. Son protocolos distintos de la alternancia genérica. StOutPageFlip.cpp lleva aviso MIT de Kirill Gavrilov. Se estudió la implementación y se escribió código propio sin copiar código ni recursos.

En RPCS3, cellVideoOut anuncia el soporte y activa el empaquetado 3D. VKPresent obtiene una textura alta o dos superficies separadas por un desplazamiento de (altura + 30) × pitch. VideoOutCalibrationPass usa la geometría 720/1470 y 750/1470 ya empleada por RPCS3. Se hacen dos pasadas de calibración a tamaño de ventana. Cada una se copia a una mitad distinta del búfer de lectura. Una barrera de transferencia a host y la espera de la valla Vulkan preceden al acceso desde CPU. No se comparte la cola Vulkan con el hilo de presentación. La ruta WSI habitual permanece activa para los demás modos al arrancar.

El coste es una espera por par, lectura a memoria y subida a dos texturas D3D11 por actualización. A 1920×1080 BGRA y 30 pares/s se transfieren unos 498 MB/s en cada sentido, más copias de CPU. A 4K se cuadruplica. DXGI utiliza el adaptador predeterminado de Windows, que puede diferir del seleccionado en Vulkan. En un equipo híbrido conviene medir el coste. La interoperabilidad de memoria externa requeriría emparejar adaptadores y gestionar propiedad y sincronización entre API.

Un buzón protegido conserva el último par pendiente. El hilo de presentación intercambia el par completo al comenzar el ciclo y mantiene ambas texturas si no hay actualización. El modo de inversión intercambia las vistas sin alterar el reloj. Cada recreación detiene y une el hilo antes de soltar los recursos. Para evitar depender de la frecuencia nominal, la cadena DXGI usa flip discard, dos búferes, latencia máxima uno, objeto de espera y Present(1,0). El escritorio decide la frecuencia. No se impone 120 Hz ni se fuerza pantalla completa exclusiva.

Vulkan FIFO limita el ritmo pero no identifica el refresco físico de cada ojo. [VK_KHR_present_wait](https://docs.vulkan.org/refpages/latest/refpages/source/vkWaitForPresentKHR.html) permite esperar un identificador. [VK_GOOGLE_display_timing](https://docs.vulkan.org/refpages/latest/refpages/source/vkGetPastPresentationTimingGOOGLE.html) devuelve datos históricos de forma asíncrona y requiere soporte del controlador. Se eligió [DXGI flip model](https://learn.microsoft.com/windows/win32/direct3ddxgi/dxgi-flip-model) por los contadores de presentación y refresco en Windows y su [control de latencia](https://learn.microsoft.com/windows/win32/direct3ddxgi/for-best-performance--use-dxgi-flip-model). El compositor puede seguir interviniendo incluso a pantalla completa.

El reloj estima el siguiente refresco a partir del último PresentRefreshCount, los envíos pendientes y SyncRefreshCount. La paridad absoluta evita arrastrar una inversión por un salto impar cuando se recuperan estadísticas válidas. Hay una ventana de error mientras llega la información. Al inicio o tras perder estadísticas se muestra temporalmente una vista mono. Tras doce muestras inválidas vuelve a alternar sin verificación y lo indica en el registro. Una transición de modo puede cambiar la referencia física de las gafas. La inversión manual permite recalibrar.

## Pruebas reproducibles

En una consola de desarrollo MSVC desde la raíz, ejecuta `cl /std:c++20 /EHsc tests\pageflip_clock.cpp /Fe:clock-test.exe` y luego `.\clock-test.exe`. Se comprueban 20 combinaciones de reloj y productor, pausas simuladas, retrasos, saltos y vuelta de contador. La simulación no ejecuta la GPU. El workflow del fork usa MSBuild Release x64 y los scripts de dependencias y empaquetado de RPCS3, comprueba el 7z y guarda su SHA-256. No publica versiones en el repositorio oficial.

Para probar la presentación de Windows de forma aislada, compila con `cl /std:c++20 /EHsc /DPAGEFLIP_INJECT_STALLS tests\pageflip_dxgi.cpp user32.lib` y ejecuta `.\pageflip_dxgi.exe`. Se abre una ventana gris durante unos 21 segundos. El código de prueba introduce tres demoras de 27 ms durante el primer intervalo de cada tamaño, interrumpe las actualizaciones durante 1,5 s, invierte el orden y termina con una entrada mono. Omite /DPAGEFLIP_INJECT_STALLS para medir sin las demoras. El proceso comprueba errores de ejecución y muestra las estadísticas para inspección.

### Resultados locales del 17 de diciembre de 2026

Prueba aislada con dos texturas grises, salida en ventana, Zig C++ 0.14.1 y el presentador de 4d12ae711. Los tamaños corresponden a los búferes. No se midió la luz del panel.

| Búfer | Intervalo de 5 s | Presentaciones | Huecos estimados | Errores de fase / muestras DXGI |
|---|---|---:|---:|---:|
| 1280×720 | Con demoras | 589 | 12 | 0/577 |
| 1280×720 | Recuperación | 600 | 0 | 0/600 |
| 1920×1080 | Con demoras | 589 | 11 | 3/577 |
| 1920×1080 | Recuperación | 600 | 0 | 0/600 |

El ensayo confirma que puede haber errores transitorios. En ambas segundas ventanas el ritmo medido fue de 120 presentaciones por segundo sin errores detectados. La prueba no incluye el coste de renderizado de PS3 ni la lectura Vulkan. Falta validar con un juego 3D, las gafas y cada combinación de pantalla y controlador.
