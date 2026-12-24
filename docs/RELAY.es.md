# Conectar por relay en RustDesk Mobile 0.2.1

Si aparece el aviso de que no se pudo volver a contactar al servidor de ID, elige **Conectar a través de relay** (*Connect via relay*). La aplicación inicia otro intento con retransmisión desde el principio. **Reintentar** repite el intento normal. **Cerrar** termina la sesión.

También puedes escribir el ID de la PC con el sufijo `/r` en la pantalla de conexión. Con un ID de ejemplo, sería `123456789/r`. Para usar esa ruta siempre con un equipo, en el menú de su tarjeta selecciona **Conéctese siempre a través de relay** (*Always connect via relay*). La actualización deja esta preferencia a tu elección.

## Por qué pudo iniciar sesión

El inicio de sesión identifica la cuenta. Para abrir el escritorio, RustDesk necesita además localizar la PC, establecer una ruta de red y obtener autorización en ese equipo. Si la ruta directa vence, el núcleo puede necesitar otra conexión al servidor de ID para solicitar la retransmisión. Esa segunda conexión puede fallar aunque la cuenta ya esté autenticada.

El error que activa el nuevo aviso es `Failed to connect via relay server: Failed to connect to rendezvous server`, con o sin `: Please try later`. En la versión 0.2.0 este caso solo ofrecía **OK**. El cambio está en `src/core/Session.cpp`. Utiliza la llamada existente `session_reconnect` con el indicador de relay cuando el usuario lo elige. No añade reintentos automáticos ni modifica las claves, los servidores, la autenticación o el cortafuegos.

La retransmisión desde el inicio todavía necesita contactar al servidor de ID. Si ese servidor no responde al primer intento, el sufijo no resolverá la interrupción. La retransmisión también puede añadir latencia.

Consulta las [pruebas realizadas](STATUS.md) y las [instrucciones de compilación](../README.es.md).
