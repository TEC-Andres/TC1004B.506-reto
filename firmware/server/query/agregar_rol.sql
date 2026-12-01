-- Roles for the dashboard: admins can add users, everyone else only reads.
-- Run once on an existing database (createDB.sql already includes the column).
USE ToolNest;

ALTER TABLE Usuario
ADD COLUMN rol ENUM('admin', 'usuario') NOT NULL DEFAULT 'usuario';
