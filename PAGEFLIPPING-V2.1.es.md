# Atajos de Software Pageflipping v2.1

Abre la ventana del juego con Vulkan y Software Pageflipping. Los dos atajos funcionan en ventana y a pantalla completa. El juego debe estar produciendo imágenes 3D para ver los dos ojos. En MotorStorm Apocalypse entra en **Opciones → Pantalla → 3D**.

| Tecla | Acción durante esta sesión |
|---|---|
| F8 | Intercambia los ojos. Una segunda pulsación recupera el orden anterior. |
| F9 | Muestra u oculta las marcas L y R en la esquina superior izquierda. |

Con las gafas puestas, pulsa F9 y mira por cada lente por separado. Debes ver L por la izquierda y R por la derecha. Si están cambiadas, pulsa F8. Vuelve a pulsar F9 para quitar las letras. Si ves las dos letras por una misma lente, comprueba la sincronización de las gafas y el modo 3D del proyector.

El aviso de estado aparece arriba a la derecha durante aproximadamente 1,5 segundos si las notificaciones de RPCS3 están visibles. Para reasignar las teclas entra en **Configuration → Keyboard Shortcuts → Game Window Shortcuts**. Busca las dos acciones que empiezan por **Pageflipping**. Comprueba que los atajos de teclado estén habilitados y que no haya teclas duplicadas.

Los cambios con F8 y F9 solo afectan a la sesión. Al abrir el juego de nuevo se parte de **Invert left and right eyes** y **Show L/R eye markers** en su configuración personalizada. Usa esas casillas si quieres cambiar el valor inicial permanentemente. La v2.1 conserva la [presentación mediante texturas compartidas de la v2](PAGEFLIPPING-V2.es.md).

El hilo de presentación lee los cambios al empezar cada par, incluso cuando repite la última imagen. Las letras se dibujan en el búfer de salida para que puedan desaparecer durante una pausa. Hacer una captura interna del juego puede omitirlas. El registro incluye el atajo recibido y el estado resultante.

Si utilizas carpetas separadas, cada instalación guarda sus propias partidas. Una vez copiadas, los cambios posteriores no se sincronizan entre versiones. Omite las actualizaciones oficiales de RPCS3 en esta instalación para conservar las funciones experimentales.
