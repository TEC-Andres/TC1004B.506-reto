-- =========================================================
-- TOOLNEST
-- =========================================================

DROP DATABASE IF EXISTS ToolNest;

CREATE DATABASE ToolNest
CHARACTER SET utf8mb4
COLLATE utf8mb4_unicode_ci;

USE ToolNest;


-- =========================================================
-- OBJETO
-- Herramientas y objetos del inventario
-- =========================================================

CREATE TABLE Objeto (
    objetoID INT UNSIGNED AUTO_INCREMENT PRIMARY KEY,
    nombreDeObjeto VARCHAR(255) NOT NULL,
    categoria VARCHAR(255) NULL,
    fabricante VARCHAR(255) NULL,
    descripcion VARCHAR(2048) NULL
) ENGINE=InnoDB;


-- =========================================================
-- USUARIO
-- Personas que utilizan ToolNest
-- =========================================================

CREATE TABLE Usuario (
    idUsuario CHAR(36) PRIMARY KEY,
    nombreDeUsuario VARCHAR(30) NOT NULL,
    fechaDeCreacion TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP,
    hashContrasena BINARY(32) NOT NULL,
    fotoDePerfil VARCHAR(255) NULL,
    descripcion VARCHAR(255) NULL,
    sexo ENUM(
        'masculino',
        'femenino',
        'otro',
        'prefiero_no_decir'
    ) NULL,
    rol ENUM('admin', 'usuario') NOT NULL DEFAULT 'usuario',
    portada VARCHAR(255) NULL
) ENGINE=InnoDB;


-- =========================================================
-- EQUIPO
-- Equipo al que pertenece un usuario
-- =========================================================

CREATE TABLE Equipo (
    equipoID CHAR(36) PRIMARY KEY,
    nombreDeEquipo VARCHAR(30) NOT NULL,
    fechaDeCreacion TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP,
    idUsuario CHAR(36) NOT NULL,
    fotoDeEquipo VARCHAR(255) NULL,
    descripcion VARCHAR(2048) NULL,

    CONSTRAINT uq_equipo_usuario UNIQUE (idUsuario),

    CONSTRAINT fk_equipo_usuario
        FOREIGN KEY (idUsuario)
        REFERENCES Usuario(idUsuario)
) ENGINE=InnoDB;


-- =========================================================
-- CAJA
-- Información y estado de cada caja ToolNest
-- =========================================================

CREATE TABLE Caja (
    cajaID CHAR(36) PRIMARY KEY,
    nombreDeCaja VARCHAR(30) NOT NULL,
    fechaDeCreacion TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP,
    localizacionAproximada POINT NULL,

    estaBloqueada BOOLEAN NOT NULL DEFAULT TRUE,
    tieneLucesEncendidas BOOLEAN NOT NULL DEFAULT FALSE,
    estaActivaProtocoloDeAlarma BOOLEAN NOT NULL DEFAULT FALSE,

    equipoID CHAR(36) NULL,

    CONSTRAINT fk_caja_equipo
        FOREIGN KEY (equipoID)
        REFERENCES Equipo(equipoID)
) ENGINE=InnoDB;


-- =========================================================
-- RFID
-- Tarjetas RFID utilizadas para identificar usuarios
-- =========================================================

CREATE TABLE RFID (
    tarjetaID VARCHAR(64) PRIMARY KEY,
    idUsuario CHAR(36) NOT NULL,
    estatus ENUM('activo', 'inactivo')
        NOT NULL DEFAULT 'activo',

    CONSTRAINT fk_rfid_usuario
        FOREIGN KEY (idUsuario)
        REFERENCES Usuario(idUsuario)
) ENGINE=InnoDB;


-- =========================================================
-- CONTROLADORES
-- Microcontrolador encargado de los módulos de la caja
-- Una caja tiene un controlador en esta configuración
-- =========================================================

CREATE TABLE Controladores (
    controladorID CHAR(36) PRIMARY KEY,
    cajaID CHAR(36) NOT NULL,
    nombreControlador VARCHAR(60) NOT NULL,
    modelo VARCHAR(60) NOT NULL,
    identificador VARCHAR(100) NULL,
    estatus ENUM('Activo', 'Inactivo')
        NOT NULL DEFAULT 'Activo',

    CONSTRAINT uq_controlador_caja UNIQUE (cajaID),

    CONSTRAINT fk_controlador_caja
        FOREIGN KEY (cajaID)
        REFERENCES Caja(cajaID)
) ENGINE=InnoDB;


-- =========================================================
-- SENSORES
-- Los cuatro sensores físicos de ToolNest
-- =========================================================

CREATE TABLE Sensores (
    sensorID CHAR(36) PRIMARY KEY,
    controladorID CHAR(36) NOT NULL,
    nombreSensor VARCHAR(60) NOT NULL,
    tipoSensor VARCHAR(50) NOT NULL,
    modelo VARCHAR(60) NULL,
    descripcion VARCHAR(2048) NULL,
    pinLectura VARCHAR(30) NULL,
    estatus ENUM('Activado', 'Desactivado')
        NOT NULL DEFAULT 'Activado',

    CONSTRAINT fk_sensor_controlador
        FOREIGN KEY (controladorID)
        REFERENCES Controladores(controladorID)
) ENGINE=InnoDB;


-- =========================================================
-- ACTUADORES
-- Los cuatro actuadores físicos de ToolNest
-- =========================================================

CREATE TABLE Actuadores (
    actuadorID CHAR(36) PRIMARY KEY,
    controladorID CHAR(36) NOT NULL,
    nombreActuador VARCHAR(60) NOT NULL,
    tipoActuador VARCHAR(50) NOT NULL,
    modelo VARCHAR(60) NULL,
    descripcion VARCHAR(2048) NULL,
    pinControl VARCHAR(50) NULL,
    estatus ENUM('Activado', 'Desactivado')
        NOT NULL DEFAULT 'Activado',

    CONSTRAINT fk_actuador_controlador
        FOREIGN KEY (controladorID)
        REFERENCES Controladores(controladorID)
) ENGINE=InnoDB;


-- =========================================================
-- ETIQUETASHERRAMIENTA
-- Códigos EPC de las etiquetas RFID UHF
-- =========================================================

CREATE TABLE EtiquetasHerramienta (
    epc VARCHAR(64) PRIMARY KEY,
    objetoID INT UNSIGNED NOT NULL,
    fechaDeRegistro TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP,
    estatus ENUM('activo', 'inactivo')
        NOT NULL DEFAULT 'activo',

    CONSTRAINT fk_etiqueta_objeto
        FOREIGN KEY (objetoID)
        REFERENCES Objeto(objetoID)
) ENGINE=InnoDB;


-- =========================================================
-- PERMISOSACCESO
-- Permisos individuales de cada usuario por caja
-- =========================================================

CREATE TABLE PermisosAcceso (
    idUsuario CHAR(36) NOT NULL,
    cajaID CHAR(36) NOT NULL,
    tienePermiso BOOLEAN NOT NULL DEFAULT FALSE,
    fechaDeAsignacion TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP,

    PRIMARY KEY (idUsuario, cajaID),

    CONSTRAINT fk_permiso_usuario
        FOREIGN KEY (idUsuario)
        REFERENCES Usuario(idUsuario),

    CONSTRAINT fk_permiso_caja
        FOREIGN KEY (cajaID)
        REFERENCES Caja(cajaID)
) ENGINE=InnoDB;


-- =========================================================
-- LECTURASSENSORES
-- Mediciones de sensores que producen valores
-- Ejemplo: LDR y TCRT5000
-- =========================================================

CREATE TABLE LecturasSensores (
    lecturaID CHAR(36) PRIMARY KEY,
    sensorID CHAR(36) NOT NULL,
    valorNumerico DECIMAL(12,4) NULL,
    valorTexto VARCHAR(255) NULL,
    unidad VARCHAR(30) NULL,
    fechaYHora TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP,

    CONSTRAINT fk_lectura_sensor
        FOREIGN KEY (sensorID)
        REFERENCES Sensores(sensorID),

    CONSTRAINT chk_lectura_valor
        CHECK (
            valorNumerico IS NOT NULL
            OR valorTexto IS NOT NULL
        )
) ENGINE=InnoDB;


-- =========================================================
-- EVENTOSINVENTARIO
-- Detección, entrada y salida de herramientas
-- =========================================================

CREATE TABLE EventosInventario (
    eventoInventarioID CHAR(36) PRIMARY KEY,
    cajaID CHAR(36) NOT NULL,
    sensorID CHAR(36) NOT NULL,
    epcLeido VARCHAR(64) NOT NULL,
    epc VARCHAR(64) NULL,

    tipoEvento ENUM(
        'deteccion',
        'entrada',
        'salida'
    ) NOT NULL,

    fechaYHora TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP,

    CONSTRAINT fk_inventario_caja
        FOREIGN KEY (cajaID)
        REFERENCES Caja(cajaID),

    CONSTRAINT fk_inventario_sensor
        FOREIGN KEY (sensorID)
        REFERENCES Sensores(sensorID),

    CONSTRAINT fk_inventario_etiqueta
        FOREIGN KEY (epc)
        REFERENCES EtiquetasHerramienta(epc)
) ENGINE=InnoDB;


-- =========================================================
-- ACCESOS
-- Intentos de apertura de la caja
-- =========================================================

CREATE TABLE Accesos (
    accesoID CHAR(36) PRIMARY KEY,
    cajaID CHAR(36) NOT NULL,
    tarjetaID VARCHAR(64) NULL,
    codigoLeido VARCHAR(64) NOT NULL,
    idUsuario CHAR(36) NULL,

    resultado ENUM(
        'autorizado',
        'denegado'
    ) NOT NULL,

    motivo VARCHAR(255) NULL,
    fechaYHora TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP,

    CONSTRAINT fk_acceso_caja
        FOREIGN KEY (cajaID)
        REFERENCES Caja(cajaID),

    CONSTRAINT fk_acceso_tarjeta
        FOREIGN KEY (tarjetaID)
        REFERENCES RFID(tarjetaID),

    CONSTRAINT fk_acceso_usuario
        FOREIGN KEY (idUsuario)
        REFERENCES Usuario(idUsuario)
) ENGINE=InnoDB;


-- =========================================================
-- EVENTOSACTUADORES
-- Acciones ejecutadas por los actuadores
-- =========================================================

CREATE TABLE EventosActuadores (
    eventoActuadorID CHAR(36) PRIMARY KEY,
    actuadorID CHAR(36) NOT NULL,

    accion ENUM(
        'encender',
        'apagar',
        'mostrar',
        'abrir',
        'cerrar',
        'activar_alarma',
        'desactivar_alarma',
        'otro'
    ) NOT NULL,

    detalle VARCHAR(2048) NULL,
    fechaYHora TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP,

    CONSTRAINT fk_evento_actuador
        FOREIGN KEY (actuadorID)
        REFERENCES Actuadores(actuadorID)
) ENGINE=InnoDB;


-- =========================================================
-- HISTORIAL
-- Registro general de eventos de ToolNest
-- =========================================================

CREATE TABLE Historial (
    historialID CHAR(36) PRIMARY KEY,
    autor VARCHAR(60) NULL,
    registroDeCambio VARCHAR(4095) NOT NULL,
    cajaID CHAR(36) NULL,
    idUsuario CHAR(36) NULL,
    fechaYHoraDeCambio TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP,

    CONSTRAINT fk_historial_caja
        FOREIGN KEY (cajaID)
        REFERENCES Caja(cajaID),

    CONSTRAINT fk_historial_usuario
        FOREIGN KEY (idUsuario)
        REFERENCES Usuario(idUsuario)
) ENGINE=InnoDB;


-- =========================================================
-- CONSULTASIA
-- Preguntas y respuestas del módulo de inteligencia artificial
-- =========================================================

CREATE TABLE ConsultasIA (
    consultaID CHAR(36) PRIMARY KEY,
    idUsuario CHAR(36) NOT NULL,
    pregunta TEXT NOT NULL,
    respuesta TEXT NOT NULL,
    fechaDeConsulta TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP,

    CONSTRAINT fk_consulta_usuario
        FOREIGN KEY (idUsuario)
        REFERENCES Usuario(idUsuario)
) ENGINE=InnoDB;


-- =========================================================
-- VERIFICACION DE TABLAS
-- =========================================================

SHOW TABLES;

USE ToolNest;

-- ==========================================
-- CORREGIR TABLA ACCESOS
-- ==========================================

-- Eliminar la llave foránea que relaciona
-- Accesos directamente con Usuario.
ALTER TABLE Accesos
DROP FOREIGN KEY fk_acceso_usuario;

-- Eliminar la columna redundante.
ALTER TABLE Accesos
DROP COLUMN idUsuario;


-- ==========================================
-- CORREGIR TABLA EVENTOSINVENTARIO
-- ==========================================

-- Eliminar la relación directa con Caja.
ALTER TABLE EventosInventario
DROP FOREIGN KEY fk_inventario_caja;

-- Eliminar la relación duplicada con EtiquetasHerramienta.
ALTER TABLE EventosInventario
DROP FOREIGN KEY fk_inventario_etiqueta;

-- Eliminar las columnas redundantes.
ALTER TABLE EventosInventario
DROP COLUMN cajaID,
DROP COLUMN epc;


-- ==========================================
-- CORREGIR TABLA SENSORES
-- ==========================================

-- Eliminar la columna de pines.
ALTER TABLE Sensores
DROP COLUMN pinLectura;


-- ==========================================
-- CORREGIR TABLA ACTUADORES
-- ==========================================

-- Eliminar la columna de pines.
ALTER TABLE Actuadores
DROP COLUMN pinControl;


-- ==========================================
-- FIN DE LAS CORRECCIONES
-- ==========================================

DESCRIBE Sensores;
DESCRIBE Actuadores;
DESCRIBE Accesos;
DESCRIBE EventosInventario;
DESCRIBE LecturasSensores;

-- epcLeido sin FK a EtiquetasHerramienta: el master guarda tambien las etiquetas sin registrar,
-- para que el dashboard las muestre en su caja y se puedan nombrar.
-- (Una base creada antes: ALTER TABLE EventosInventario DROP FOREIGN KEY fk_evento_etiqueta;)