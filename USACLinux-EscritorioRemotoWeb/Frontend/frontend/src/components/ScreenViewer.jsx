// ScreenViewer.jsx
import { useState, useEffect, useRef } from "react";
import {
    captureScreenshot,
    getScreenResolution,
    moveMouse,
    sendKeyEvent,
    getUserRole
} from "../services/api";
import "../styles/ScreenViewer.css";
import Header from "./Header";
import SystemMetrics from "./SystemMetrics";

export default function ScreenViewer() {
    const [screenshot, setScreenshot] = useState(null);
    const [resolution, setResolution] = useState({ width: 0, height: 0 });
    const [mousePos, setMousePos] = useState({ x: 0, y: 0 });
    const [controlEnabled, setControlEnabled] = useState(false);
    const [keyboardEnabled, setKeyboardEnabled] = useState(false);
    const [userRole, setUserRole] = useState("");

    const imgRef = useRef(null);
    const lastMouseMoveTime = useRef(0);
    const mouseThrottleMs = 50;

    useEffect(() => {
        const role = getUserRole();
        setUserRole(role);
        if (role === "remote_control") setControlEnabled(true);

        getScreenResolution().then(setResolution).catch(console.error);
        handleCapture();
    }, []);

    useEffect(() => {
        const interval = setInterval(handleCapture, 1000);
        return () => clearInterval(interval);
    }, []);

    useEffect(() => {
        if (!keyboardEnabled || userRole !== "remote_control") return;

        const handleKeyDown = (e) => {
            e.preventDefault();
            const keyMap = {
                'Escape': 1, 'Enter': 28, 'Backspace': 14, 'Tab': 15, 'Space': 57,
                'ArrowUp': 103, 'ArrowDown': 108, 'ArrowLeft': 105, 'ArrowRight': 106,
                '0': 11, '1': 2, '2': 3, '3': 4, '4': 5, '5': 6, '6': 7, '7': 8, '8': 9, '9': 10,
                'a': 30, 'b': 48, 'c': 46, 'd': 32, 'e': 18, 'f': 33, 'g': 34, 'h': 35, 'i': 23, 'j': 36,
                'k': 37, 'l': 38, 'm': 50, 'n': 49, 'o': 24, 'p': 25, 'q': 16, 'r': 19, 's': 31, 't': 20,
                'u': 22, 'v': 47, 'w': 17, 'x': 45, 'y': 21, 'z': 44,
                'A': 30, 'B': 48, 'C': 46, 'D': 32, 'E': 18, 'F': 33, 'G': 34, 'H': 35, 'I': 23, 'J': 36,
                'K': 37, 'L': 38, 'M': 50, 'N': 49, 'O': 24, 'P': 25, 'Q': 16, 'R': 19, 'S': 31, 'T': 20,
                'U': 22, 'V': 47, 'W': 17, 'X': 45, 'Y': 21, 'Z': 44,
            };
            const keyCode = keyMap[e.key];
            if (keyCode) sendKeyEvent(keyCode);
        };

        window.addEventListener('keydown', handleKeyDown);
        return () => window.removeEventListener('keydown', handleKeyDown);
    }, [keyboardEnabled, userRole]);

    const handleCapture = async () => {
        try {
            const blob = await captureScreenshot();
            const url = URL.createObjectURL(blob);
            if (screenshot) URL.revokeObjectURL(screenshot);
            setScreenshot(url);
        } catch (err) {
            console.error("Error capturando:", err);
        }
    };

    const getRemoteCoordinates = (e) => {
        if (!imgRef.current) return null;

        // Obtener dimensiones exactas de la imagen renderizada
        const rect = imgRef.current.getBoundingClientRect();

        // Calcular posición relativa dentro de la imagen
        const relativeX = e.clientX - rect.left;
        const relativeY = e.clientY - rect.top;

        // Verificar que el click esté dentro de la imagen
        if (relativeX < 0 || relativeY < 0 || relativeX > rect.width || relativeY > rect.height) {
            console.log('[COORDS] Click fuera de la imagen');
            return null;
        }

        // Convertir a coordenadas de la VM
        const x = Math.floor((relativeX / rect.width) * resolution.width);
        const y = Math.floor((relativeY / rect.height) * resolution.height);

        // Limitar a los bordes de la pantalla
        const clampedX = Math.max(0, Math.min(resolution.width - 1, x));
        const clampedY = Math.max(0, Math.min(resolution.height - 1, y));

        // Debug: log de coordenadas
        console.log('[COORDS]', {
            client: { x: e.clientX, y: e.clientY },
            rect: { left: rect.left, top: rect.top, width: rect.width, height: rect.height },
            relative: { x: relativeX, y: relativeY },
            resolution: resolution,
            calculated: { x, y },
            final: { x: clampedX, y: clampedY }
        });

        return { x: clampedX, y: clampedY };
    };

    const handleMouseMove = (e) => {
        if (!controlEnabled || userRole !== "remote_control") return;
        const coords = getRemoteCoordinates(e);
        if (!coords) return;
        setMousePos(coords);

        const now = Date.now();
        if (now - lastMouseMoveTime.current < mouseThrottleMs) return;
        lastMouseMoveTime.current = now;

        moveMouse(coords.x, coords.y, 0).catch(console.error);
    };

    const handleMouseDown = (e) => {
        if (!controlEnabled || userRole !== "remote_control") return;
        e.preventDefault();
        const coords = getRemoteCoordinates(e);
        if (!coords) return;
        const clickType = e.button === 0 ? 1 : e.button === 2 ? 2 : 3;

        // Actualizar posición del cursor virtual exactamente en el click
        setMousePos(coords);

        // Mostrar indicador visual de click en la posición (se borra tras 300ms)
        const indicatorId = `click-${Date.now()}`;
        const indicator = document.createElement('span');
        indicator.className = 'click-indicator';
        indicator.id = indicatorId;
        indicator.style.left = `calc(${(coords.x / resolution.width) * 100}% )`;
        indicator.style.top = `calc(${(coords.y / resolution.height) * 100}% )`;
        // Añadir al wrapper (si existe)
        const wrapper = document.querySelector('.screenshot-wrapper');
        if (wrapper) {
            wrapper.appendChild(indicator);
            setTimeout(() => {
                const el = document.getElementById(indicatorId);
                if (el && el.parentNode) el.parentNode.removeChild(el);
            }, 300);
        }

        console.log('[CLICK] Enviando click:', { coords, clickType, button: e.button, resolution });

        // Primero actualizar la UI, luego enviar al backend/kernel
        moveMouse(coords.x, coords.y, clickType).catch(console.error);
    };

    const handleContextMenu = (e) => {
        if (controlEnabled) e.preventDefault();
    };

    const handleLogout = () => {
        window.location.reload();
    };

    return (
        <div className="screen-viewer">
            <Header role={userRole} onLogout={handleLogout} />

            <div className="main-layout">
                {/* MÉTRICAS ÚNICAS */}
                <SystemMetrics />

                {/* PANTALLA + CONTROLES */}
                <div className="viewer-content">
                    <div className="viewer-controls">
                        <span className="resolution">
                            Resolución: {resolution.width}×{resolution.height}
                        </span>

                        {userRole === "remote_control" && (
                            <>
                                <label className="control-toggle">
                                    <input
                                        type="checkbox"
                                        checked={controlEnabled}
                                        onChange={(e) => setControlEnabled(e.target.checked)}
                                    />
                                    <span>Control de Mouse</span>
                                </label>

                                <label className="control-toggle">
                                    <input
                                        type="checkbox"
                                        checked={keyboardEnabled}
                                        onChange={(e) => setKeyboardEnabled(e.target.checked)}
                                    />
                                    <span>Control de Teclado</span>
                                </label>
                            </>
                        )}
                    </div>

                    <div className="screenshot-container">
                        {screenshot ? (
                            <div className="screenshot-wrapper">
                                <img
                                    ref={imgRef}
                                    src={screenshot}
                                    alt="Escritorio remoto"
                                    className={`screenshot-img ${controlEnabled ? 'interactive' : ''}`}
                                    onMouseMove={handleMouseMove}
                                    onMouseDown={handleMouseDown}
                                    onContextMenu={handleContextMenu}
                                    style={{ cursor: controlEnabled ? 'none' : 'default' }}
                                />
                                {controlEnabled && (
                                    <div
                                        className="virtual-cursor"
                                        style={{
                                            left: `${(mousePos.x / resolution.width) * 100}%`,
                                            top: `${(mousePos.y / resolution.height) * 100}%`
                                        }}
                                    />
                                )}
                            </div>
                        ) : (
                            <div className="no-screenshot">
                                <p>Cargando escritorio remoto...</p>
                            </div>
                        )}

                        {/* Notificación de teclado DENTRO del contenedor */}
                        {keyboardEnabled && (
                            <div className="keyboard-hint">
                                Teclado activo – Tus teclas se envían al equipo remoto
                            </div>
                        )}
                    </div>
                </div>
            </div>
        </div>
    );
}