-- Una sola caja: todo lo de "Caja sensores" (dieguito, controlador 1) pasa a "Caja RFID"
-- (jared, controlador 2) y "Caja sensores" se borra. Las lecturas y eventos se conservan:
-- siguen ligados a los mismos sensorID / actuadorID, solo cambia su controlador.
-- El master (helperSQL.h) busca el controladorID en la lista Controladores.identificador ('2,1,3':
-- jared, dieguito e inventario, que manda las herramientas que entran y salen).
USE ToolNest;
START TRANSACTION;

SELECT cajaID INTO @kSensores FROM Caja WHERE nombreDeCaja = 'Caja sensores';
SELECT cajaID INTO @kRfid FROM Caja WHERE nombreDeCaja = 'Caja RFID';
SELECT controladorID INTO @cDieguito FROM Controladores WHERE cajaID = @kSensores;
SELECT controladorID INTO @cJared FROM Controladores WHERE cajaID = @kRfid;

UPDATE Sensores SET controladorID = @cJared WHERE controladorID = @cDieguito;
UPDATE Actuadores SET controladorID = @cJared WHERE controladorID = @cDieguito;

UPDATE Accesos SET cajaID = @kRfid WHERE cajaID = @kSensores;
UPDATE Historial SET cajaID = @kRfid WHERE cajaID = @kSensores;
-- If the same user already has a permission on Caja RFID, keep that one.
UPDATE IGNORE PermisosAcceso SET cajaID = @kRfid WHERE cajaID = @kSensores;
DELETE FROM PermisosAcceso WHERE cajaID = @kSensores;

DELETE FROM Controladores WHERE controladorID = @cDieguito;
UPDATE Controladores SET identificador = '2,1,3' WHERE controladorID = @cJared;
DELETE FROM Caja WHERE cajaID = @kSensores;

COMMIT;
