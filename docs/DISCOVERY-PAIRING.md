# Emparejamiento por descubrimiento

Una alternativa al QR y al USB: el PC se anuncia en la red local, el teléfono lo muestra en una lista y el emparejamiento se confirma comparando un número de seis dígitos en los dos aparatos. Solo existe en el agente C++/Qt y en las apps modificadas de este fork; el agente .NET no lo entiende, así que el QR y el USB siguen funcionando igual.

## Activación

El PC solo se anuncia y atiende solicitudes con `lan.enabled` y `lan.discoverable` en `true` (Ajustes › Conexión › «Dejar que los teléfonos encuentren este PC en la red»; `discoverable` es `false` por defecto). Los cambios se aplican al reiniciar el agente.

## Baliza

UDP multicast al grupo `239.255.42.100`, puerto `45456`, TTL 1, cada 2 s y por cada interfaz con multicast. El datagrama es JSON compacto de menos de 512 bytes: `{"app":"phonebox","fp":"<sha256 del certificado, 64 hex en minúscula>","name":"<nombre del PC>","port":<puerto Wi-Fi>,"v":1}`. No lleva ninguna clave. La baliza no es de confianza: cualquiera en la red puede enviar una igual. El teléfono la trata como una sugerencia de dónde conectar.

La dirección del PC es la de origen del datagrama. Un PC que no se oye en 7 s deja de mostrarse.

## Solicitud

Todas las llamadas van por TLS al puerto Wi-Fi, sin clave, y el teléfono acepta cualquier certificado en esta fase pero **guarda su huella SHA-256** (la que ve en la conexión, no la de la baliza).

1. `POST /api/pair/request` con `{"name":"<nombre del teléfono>","nonce":"<32 hex al azar>"}`. Respuesta `200 {"id","nonce":"<32 hex del PC>","expiresAt"}`; `400` datos inválidos, `409` ya hay una solicitud esperando, `429` más de 6 por minuto, `403` el PC no permite solicitudes.
2. El teléfono calcula el número y lo muestra: `code = (SHA-256("phonebox-pair-v1" ‖ huella(32 bytes) ‖ nonceTeléfono(16 bytes) ‖ nonceAgente(16 bytes))[0..3] como entero de 32 bits big endian) mod 1 000 000`, con ceros a la izquierda hasta seis dígitos. El PC muestra el mismo número en un aviso con el nombre del teléfono.
3. El usuario compara los dos números y acepta o rechaza en el PC. Si alguien se interpone con otro certificado, la huella que ve el teléfono cambia y los números no coinciden.
4. El teléfono consulta cada segundo `POST /api/pair/poll` con `{"id","nonce":"<su nonce>"}`. Respuestas: `{"state":"pending"}`, `{"state":"rejected"}`, `{"state":"expired"}` (la solicitud dura 2 min) o, una sola vez, `{"state":"accepted", ...}` con el mismo cuerpo que `POST /api/pair/claim` (`pc`, `port`, `token`, `fingerprint`, `hosts`, `macs`). `403` si el `id` o el `nonce` no valen.
5. El teléfono comprueba que `fingerprint` coincida con la huella que vio, y guarda el PC como si hubiera leído el QR.

El PC no registra el número ni el nombre.
