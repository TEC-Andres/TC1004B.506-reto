-- Minimum rows so the master's 3 s writes (test/sendMessages/helperSQL.h) land in ToolNest.
-- identificador = the controladorID each board sends; tipoSensor / tipoActuador = the names
-- in helperSQL.h. One Controlador per Caja (Controladores.cajaID is UNIQUE).
-- Run once: mysql ... ToolNest < seed.sql
USE ToolNest;
START TRANSACTION;

SET @caja1 = UUID(), @caja2 = UUID(), @ctrl1 = UUID(), @ctrl2 = UUID();

INSERT INTO Caja (cajaID, nombreDeCaja, estaBloqueada, tieneLucesEncendidas, estaActivaProtocoloDeAlarma)
VALUES (@caja1, 'Caja sensores', 1, 0, 0),
       (@caja2, 'Caja RFID', 1, 0, 0);

INSERT INTO Controladores (controladorID, cajaID, nombreControlador, modelo, identificador, estatus)
VALUES (@ctrl1, @caja1, 'dieguito', 'NodeMCU ESP8266', '1', 'Activo'),
       (@ctrl2, @caja2, 'jared', 'NodeMCU ESP8266', '2', 'Activo');

INSERT INTO Sensores (sensorID, controladorID, nombreSensor, tipoSensor, modelo, pinLectura, estatus)
VALUES (UUID(), @ctrl1, 'Luz', 'LDR', 'LDR', 'A0', 'Activado'),
       (UUID(), @ctrl1, 'Presencia', 'TCRT5000', 'TCRT5000', 'D5', 'Activado'),
       (UUID(), @ctrl2, 'Lector UHF', 'YRM100', 'YRM100', 'D3/D4', 'Activado');

INSERT INTO Actuadores (actuadorID, controladorID, nombreActuador, tipoActuador, modelo, pinControl, estatus)
VALUES (UUID(), @ctrl1, 'Alarma', 'BUZZER_ACTIVO', 'Buzzer activo', 'D7', 'Activado'),
       (UUID(), @ctrl1, 'Melodia', 'BUZZER_PASIVO', 'Buzzer pasivo', 'D6', 'Activado'),
       (UUID(), @ctrl1, 'Luz RGB', 'LED_RGB', 'LED RGB catodo comun', 'D1/D2/D0', 'Activado'),
       (UUID(), @ctrl2, 'Puerta', 'SERVO', 'Servo', 'GPIO3', 'Activado');

-- HF cards registered in jared.cpp (door.addCard), as tarjetaHex() writes them.
-- Placeholder users: the hash is of a random UUID, so nobody can log in with them.
SET @uA = UUID(), @uB = UUID(), @uC = UUID();
INSERT INTO Usuario (idUsuario, nombreDeUsuario, hashContrasena)
VALUES (@uA, 'Tarjeta A', UNHEX(SHA2(UUID(), 256))),
       (@uB, 'Tarjeta B', UNHEX(SHA2(UUID(), 256))),
       (@uC, 'Tarjeta C', UNHEX(SHA2(UUID(), 256)));
INSERT INTO RFID (tarjetaID, idUsuario, estatus)
VALUES ('ED5A1906', @uA, 'activo'),
       ('AB3C5B06', @uB, 'activo'),
       ('0A2DF905', @uC, 'activo');

-- Not here: EtiquetasHerramienta needs a real UHF EPC (jared.cpp only has a placeholder).
-- Until one is added, UHF reads land in Accesos (tarjetaID = NULL) and EventosInventario stays empty.
-- Not idempotent: run once on an empty DB (RFID.tarjetaID is a PK, a rerun fails and rolls back).

COMMIT;
