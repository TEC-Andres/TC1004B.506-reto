SHOW TABLES;

SELECT * FROM YRM;
SELECT * FROM Historial;

SHOW COLUMNS FROM Historial;

SHOW DATABASES LIKE 'ToolNest';


-- ---- Lo que escribe el master (test/sendMessages/helperSQL.h), cada 5 s ----

-- Lecturas por sensor (LDR promedio, TCRT5000 % del tiempo con objeto)
SELECT l.fechaYHora, c.identificador AS ctrl, s.tipoSensor, l.valorNumerico, l.valorTexto, l.unidad
FROM LecturasSensores l JOIN Sensores s ON s.sensorID = l.sensorID
JOIN Controladores c ON c.controladorID = s.controladorID
ORDER BY l.fechaYHora DESC LIMIT 50;

-- Lecturas de tarjetas / tags
SELECT a.fechaYHora, c.identificador AS ctrl, a.codigoLeido, a.tarjetaID, a.resultado, a.motivo
FROM Accesos a JOIN Controladores c ON c.cajaID = a.cajaID
ORDER BY a.fechaYHora DESC LIMIT 50;

-- Tags UHF registrados que se detectaron
SELECT e.fechaYHora, e.epcLeido, e.tipoEvento FROM EventosInventario e ORDER BY e.fechaYHora DESC LIMIT 50;

-- Cambios de actuadores (buzzers, LED, servo)
SELECT e.fechaYHora, c.identificador AS ctrl, a.tipoActuador, e.accion, e.detalle
FROM EventosActuadores e JOIN Actuadores a ON a.actuadorID = e.actuadorID
JOIN Controladores c ON c.controladorID = a.controladorID
ORDER BY e.fechaYHora DESC LIMIT 50;

-- Estado actual de cada caja
SELECT c.identificador AS ctrl, k.nombreDeCaja, k.estaBloqueada, k.tieneLucesEncendidas, k.estaActivaProtocoloDeAlarma
FROM Caja k JOIN Controladores c ON c.cajaID = k.cajaID;
