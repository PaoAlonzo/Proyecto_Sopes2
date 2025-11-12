// Configuración de la API
// CAMBIAR SEGÚN DÓNDE CORRA EL BACKEND:
// - Si frontend y backend están en la misma máquina: usar "/api" (proxy)
// - Si backend está en la VM y frontend en Windows: usar IP directa

const BACKEND_IP = "192.168.240.128"; // IP de la VM Linux
const API_URL = `http://${BACKEND_IP}:8080`; // Conexión directa al backend

// Almacenamiento del token en memoria
let authToken = null;
let userRole = null;

/**
 * Maneja errores de autenticación (token expirado/inválido)
 * Hace logout automático y recarga la página
 */
function handleAuthError() {
  console.error('[AUTH] Token inválido o expirado - Cerrando sesión');
  localStorage.removeItem('authToken');
  localStorage.removeItem('userRole');
  authToken = null;
  userRole = null;
  alert('Tu sesión ha expirado. Por favor, inicia sesión nuevamente.');
  window.location.reload();
}

/**
 * Wrapper para hacer peticiones con manejo automático de errores de auth
 */
async function authenticatedFetch(url, options = {}) {
  const token = authToken || localStorage.getItem("authToken");

  const response = await fetch(url, {
    ...options,
    headers: {
      ...options.headers,
      "Authorization": `Bearer ${token}`
    }
  });

  // Detectar token inválido/expirado
  if (response.status === 401 || response.status === 403) {
    handleAuthError();
    throw new Error('Token inválido o expirado');
  }

  return response;
}

// =====================================================
// AUTENTICACIÓN
// =====================================================

/**
 * Inicia sesión y obtiene un token
 * @param {string} username - Nombre de usuario
 * @param {string} password - Contraseña
 * @returns {Promise<{status: string, role?: string, token?: string, message?: string}>}
 */
export async function loginUser(username, password) {
  try {
    console.log('loginUser: Iniciando petición a', `${API_URL}/login`);
    console.log('loginUser: Datos:', { username, password });

    const response = await fetch(`${API_URL}/login`, {
      method: "POST",
      headers: { "Content-Type": "application/json" },
      body: JSON.stringify({ username, password })
    });

    console.log('loginUser: Respuesta recibida', response.status);

    const data = await response.json();

    console.log('loginUser: Datos parseados', data);

    // Formato nuevo: { status: "ok", role: "remote_view", token: "abc123..." }
    if (data.status === "ok" && data.token) {
      authToken = data.token;
      userRole = data.role;

      // Guardar en localStorage para persistencia
      localStorage.setItem("authToken", data.token);
      localStorage.setItem("userRole", data.role);

      return {
        success: true,
        role: data.role,
        token: data.token
      };
    }

    return {
      success: false,
      message: data.message || "Autenticación fallida"
    };
  } catch (err) {
    console.error("Error en loginUser:", err);
    return {
      success: false,
      message: "Error de conexión con el servidor"
    };
  }
}

/**
 * Cierra sesión (limpia el token)
 */
export function logoutUser() {
  authToken = null;
  userRole = null;
  localStorage.removeItem("authToken");
  localStorage.removeItem("userRole");
}

/**
 * Restaura la sesión desde localStorage
 * @returns {boolean} true si hay sesión válida
 */
export function restoreSession() {
  const token = localStorage.getItem("authToken");
  const role = localStorage.getItem("userRole");

  if (token && role) {
    authToken = token;
    userRole = role;
    return true;
  }
  return false;
}

/**
 * Obtiene el rol del usuario actual
 * @returns {string|null}
 */
export function getUserRole() {
  return userRole;
}

// =====================================================
// VISUALIZACIÓN (requiere remote_view o superior)
// =====================================================

/**
 * Obtiene la resolución de la pantalla
 * @returns {Promise<{width: number, height: number}>}
 */
export async function getScreenResolution() {
  try {
    const response = await authenticatedFetch(`${API_URL}/screen`, {
      method: "GET"
    });

    if (!response.ok) {
      throw new Error(`HTTP ${response.status}`);
    }

    const data = await response.json();
    return data; // { width: 1920, height: 1080 }
  } catch (err) {
    console.error("Error en getScreenResolution:", err);
    return { width: 0, height: 0 };
  }
}

/**
 * Captura la pantalla actual
 * @returns {Promise<Blob>} Imagen en formato BMP
 */
export async function captureScreenshot() {
  try {
    const response = await authenticatedFetch(`${API_URL}/screenshot`, {
      method: "GET"
    });

    if (!response.ok) {
      throw new Error(`HTTP ${response.status}`);
    }

    const blob = await response.blob();
    return blob;
  } catch (err) {
    console.error("Error en captureScreenshot:", err);
    return new Blob();
  }
}

/**
 * Obtiene el uso de CPU en porcentaje
 * @returns {Promise<{cpu_usage: number}>}
 */
export async function getCPUUsage() {
  try {
    const response = await authenticatedFetch(`${API_URL}/cpu`, {
      method: "GET"
    });

    if (!response.ok) {
      throw new Error(`HTTP ${response.status}`);
    }

    const data = await response.json();
    return data; // { cpu_usage: 45 }
  } catch (err) {
    console.error("Error en getCPUUsage:", err);
    return { cpu_usage: 0 };
  }
}

/**
 * Obtiene el uso de RAM en porcentaje
 * @returns {Promise<{ram_usage: number, ram_total: number, ram_used: number}>}
 */
export async function getRAMUsage() {
  try {
    const response = await authenticatedFetch(`${API_URL}/ram`, {
      method: "GET"
    });

    if (!response.ok) {
      throw new Error(`HTTP ${response.status}`);
    }

    const data = await response.json();
    return data; // { ram_usage: 67, ram_total: 8589934592, ram_used: 5758468096 }
  } catch (err) {
    console.error("Error en getRAMUsage:", err);
    return { ram_usage: 0, ram_total: 0, ram_used: 0 };
  }
}

// =====================================================
// CONTROL REMOTO (requiere remote_control)
// =====================================================

/**
 * Mueve el cursor del mouse y opcionalmente hace click
 * @param {number} x - Coordenada X (relativa)
 * @param {number} y - Coordenada Y (relativa)
 * @param {number} click - 0=solo mover, 1=click izq, 2=click der, 3=click medio
 * @returns {Promise<{status: string}>}
 */
export async function moveMouse(x, y, click = 0) {
  try {
    const response = await authenticatedFetch(`${API_URL}/mouse`, {
      method: "POST",
      headers: {
        "Content-Type": "application/json"
      },
      body: JSON.stringify({ x, y, click })
    });

    if (!response.ok) {
      throw new Error(`HTTP ${response.status}`);
    }

    const data = await response.json();
    return data; // { status: "ok", x: 10, y: 20, click: 0 }
  } catch (err) {
    console.error("Error en moveMouse:", err);
    return { status: "error" };
  }
}

/**
 * Envía un evento de teclado
 * @param {number} keycode - Código de la tecla (Linux keycodes)
 * @returns {Promise<{status: string}>}
 */
export async function sendKeyEvent(keycode) {
  try {
    const response = await authenticatedFetch(`${API_URL}/key`, {
      method: "POST",
      headers: {
        "Content-Type": "application/json"
      },
      body: JSON.stringify({ keycode })
    });

    if (!response.ok) {
      throw new Error(`HTTP ${response.status}`);
    }

    const data = await response.json();
    return data; // { status: "ok", keycode: 28 }
  } catch (err) {
    console.error("Error en sendKeyEvent:", err);
    return { status: "error" };
  }
}

// =====================================================
// UTILIDADES
// =====================================================

/**
 * Polling de métricas del sistema
 * @param {function} callback - Función que recibe {cpu, ram}
 * @param {number} interval - Intervalo en ms (default: 2000)
 * @returns {function} Función para detener el polling
 */
export function startMetricsPolling(callback, interval = 2000) {
  let isRunning = true;

  async function poll() {
    if (!isRunning) return;

    try {
      const [cpu, ram] = await Promise.all([
        getCPUUsage(),
        getRAMUsage()
      ]);

      console.log('[METRICS POLL] CPU response:', cpu);
      console.log('[METRICS POLL] RAM response:', ram);

      callback({
        cpu: cpu.cpu_usage,
        ram: ram.ram_usage,
        ramTotal: ram.ram_total || 0,
        ramUsed: ram.ram_used || 0
      });
    } catch (err) {
      console.error("Error en polling de métricas:", err);
    }

    if (isRunning) {
      setTimeout(poll, interval);
    }
  }

  poll(); // Iniciar inmediatamente

  // Retornar función para detener
  return () => {
    isRunning = false;
  };
}

/**
 * Descarga una captura de pantalla
 * @returns {Promise<string>} URL del objeto blob
 */
export async function downloadScreenshot() {
  try {
    const blob = await captureScreenshot();
    const url = URL.createObjectURL(blob);

    // Crear enlace temporal para descarga
    const a = document.createElement('a');
    a.href = url;
    a.download = `screenshot_${Date.now()}.bmp`;
    document.body.appendChild(a);
    a.click();
    document.body.removeChild(a);

    // Limpiar URL después de un tiempo
    setTimeout(() => URL.revokeObjectURL(url), 100);

    return url;
  } catch (err) {
    console.error("Error descargando screenshot:", err);
    throw err;
  }
}
