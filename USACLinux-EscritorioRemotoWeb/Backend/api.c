#define _GNU_SOURCE
#include <ulfius.h>
#include <jansson.h>
#include <stdio.h>
#include <unistd.h>
#include <sys/syscall.h>
#include <security/pam_appl.h>
#include <pwd.h>
#include <grp.h>
#include <string.h>
#include <stdlib.h>
#include <stdint.h>
#include <sys/types.h>
#include <errno.h>
#include <time.h>

#define PORT 8080

// Syscalls personalizados (números de llamadas al sistema)
#define syscall_mover_mouse 548
#define syscall_enviar_tecla 549
#define syscall_resolucion_pantalla 550
#define syscall_capturar_pantalla 551
#define syscall_uso_cpu 552
#define syscall_uso_ram 553

/*************** Estructuras para captura de pantalla ****************/
struct screenshot_metadata {
    uint32_t width;
    uint32_t height;
    uint32_t pitch;
    uint32_t format;
    uint64_t data_size;
} __attribute__((packed));

struct screenshot_buffer {
    uint64_t capacity;
    uint64_t bytes_written;
    struct screenshot_metadata meta;
    uint8_t pixel_data[];
} __attribute__((packed));

/*************** Sistema de sesiones y tokens ***************/
struct UserSession {
    char username[64];
    char role[16];
    char token[33]; 
    time_t expiry_time;
};

// Array para almacenar sesiones activas
static struct UserSession active_sessions[100];
static int total_sessions = 0;

// Genera un token alfanumérico aleatorio
static void create_random_token(char *token_buffer, size_t length) {
    const char *charset = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz";
    for (size_t i = 0; i < length - 1; i++) {
        token_buffer[i] = charset[rand() % 62];
    }
    token_buffer[length - 1] = '\0';
}

// Busca el rol asociado a un token válido
static int find_role_by_token(const char *token, const char **role_output) {
    time_t current_time = time(NULL);
    for (int i = 0; i < total_sessions; i++) {
        if (strcmp(active_sessions[i].token, token) == 0 && 
            active_sessions[i].expiry_time > current_time) {
            *role_output = active_sessions[i].role;
            return 1; // Token válido encontrado
        }
    }
    return 0; // Token no encontrado o expirado
}

// Verifica si el usuario tiene el rol requerido
static int check_user_authorization(const struct _u_request *request, const char *required_role) {
    const char *auth_header = u_map_get(request->map_header, "Authorization");
    
    printf("[AUTH] Token recibido: %s\n", auth_header ? auth_header : "(null)");
    
    if (!auth_header) {
        printf("[AUTH] No se envió token\n");
        return 0; // Sin token de autorización
    }

    // Extraer token 
    const char *auth_token = auth_header;
    if (strncmp(auth_header, "Bearer ", 7) == 0) {
        auth_token = auth_header + 7; // Saltar 
    }

    const char *user_role;
    if (find_role_by_token(auth_token, &user_role)) {
        printf("[AUTH] Token válido. Rol del usuario: %s, Rol requerido: %s\n", user_role, required_role);
        
        // remote_control tiene todos los permisos (incluye remote_view)
        if (strcmp(required_role, "remote_view") == 0 && 
            strcmp(user_role, "remote_control") == 0) {
            printf("[AUTH] ✓ Autorizado (remote_control tiene acceso a remote_view)\n");
            return 1;
        }
        
        int authorized = strcmp(user_role, required_role) == 0;
        printf("[AUTH] %s\n", authorized ? "✓ Autorizado" : "✗ Denegado");
        return authorized;
    }
    
    printf("[AUTH] Token inválido o expirado\n");
    return 0; // Token inválido
}

/*************** Funciones PAM y roles ***************/
// Verifica si un usuario pertenece a un grupo específico
int user_in_group(const char *username, const char *groupname) {
    if (!username || !groupname) return -1;

    // Obtener información del usuario
    struct passwd *user_info = getpwnam(username);
    if (!user_info) return -1;

    // Obtener lista de grupos del usuario
    gid_t *group_list = NULL;
    int num_groups = 0;
    
    // Primer llamado para obtener el número de grupos
    num_groups = getgrouplist(username, user_info->pw_gid, NULL, &num_groups);
    if (num_groups <= 0) num_groups = 32; // Valor por defecto

    group_list = malloc(sizeof(gid_t) * num_groups);
    if (!group_list) return -1;

    // Segundo llamado para obtener la lista real
    if (getgrouplist(username, user_info->pw_gid, group_list, &num_groups) == -1) {
        free(group_list);
        return -1;
    }

    // Buscar el grupo en la lista
    int is_member = 0;
    for (int i = 0; i < num_groups; i++) {
        struct group *group_info = getgrgid(group_list[i]);
        if (group_info && group_info->gr_name && 
            strcmp(group_info->gr_name, groupname) == 0) {
            is_member = 1;
            break;
        }
    }

    free(group_list);
    return is_member;
}

// Callback PAM  con manejo de errores
int pam_conversation_callback(int num_msg, const struct pam_message **msg,
                               struct pam_response **resp, void *appdata_ptr) {
    if (num_msg <= 0) return PAM_CONV_ERR;

    struct pam_response *responses = calloc(num_msg, sizeof(struct pam_response));
    if (!responses) return PAM_CONV_ERR;

    const char *password = (const char *)appdata_ptr;
    
    for (int i = 0; i < num_msg; i++) {
        responses[i].resp = NULL;
        responses[i].resp_retcode = 0;
        
        if (msg[i]->msg_style == PAM_PROMPT_ECHO_OFF) {
            // Solicitud de contraseña
            if (password) {
                responses[i].resp = strdup(password);
            }
        } else if (msg[i]->msg_style == PAM_PROMPT_ECHO_ON) {
            // Solicitud de usuario (opcional)
            responses[i].resp = NULL;
        } else {
            // Error en otros tipos de mensaje
            for (int j = 0; j <= i; j++) {
                if (responses[j].resp) free(responses[j].resp);
            }
            free(responses);
            return PAM_CONV_ERR;
        }
    }

    *resp = responses;
    return PAM_SUCCESS;
}

// Función completa de autenticación PAM con determinación de rol
int authenticate_and_get_role(const char *username, const char *password, 
                               const char **role_output, char **error_msg) {
    if (!username || !password || !role_output) return -1;

    *role_output = "none";
    if (error_msg) *error_msg = NULL;

    // Crear copia de la contraseña para PAM
    char *password_copy = strdup(password);
    if (!password_copy) return -1;

    // Configurar conversación PAM
    struct pam_conv conv = {
        .conv = pam_conversation_callback,
        .appdata_ptr = (void *)password_copy
    };
    
    pam_handle_t *pamh = NULL;
    
    // Iniciar sesión PAM
    int pam_result = pam_start("login", username, &conv, &pamh);
    if (pam_result != PAM_SUCCESS) {
        if (pamh && error_msg) {
            const char *err_str = pam_strerror(pamh, pam_result);
            if (err_str) *error_msg = strdup(err_str);
        }
        free(password_copy);
        if (pamh) pam_end(pamh, pam_result);
        return pam_result;
    }

    // Autenticar usuario
    pam_result = pam_authenticate(pamh, 0);
    if (pam_result != PAM_SUCCESS) {
        if (error_msg) {
            const char *err_str = pam_strerror(pamh, pam_result);
            if (err_str) *error_msg = strdup(err_str);
        }
        pam_end(pamh, pam_result);
        free(password_copy);
        return pam_result;
    }

    // Validar cuenta
    pam_result = pam_acct_mgmt(pamh, 0);
    if (pam_result != PAM_SUCCESS) {
        if (error_msg) {
            const char *err_str = pam_strerror(pamh, pam_result);
            if (err_str) *error_msg = strdup(err_str);
        }
        pam_end(pamh, pam_result);
        free(password_copy);
        return pam_result;
    }

    // Determinar rol basado en grupos
    int has_control = user_in_group(username, "remote_control");
    int has_view = 0;
    
    if (!has_control) {
        has_view = user_in_group(username, "remote_view");
    }

    if (has_control == 1) {
        *role_output = "remote_control";
    } else if (has_view == 1) {
        *role_output = "remote_view";
    } else {
        *role_output = "none";
    }

    pam_end(pamh, PAM_SUCCESS);
    free(password_copy);
    
    return 0; 
}

/*************** Callbacks API ***************/

// POST /login - Autenticación con generación de token
int callback_login(const struct _u_request *request,
                   struct _u_response *response, void *user_data) {

    // Headers CORS
    ulfius_add_header_to_response(response, "Access-Control-Allow-Origin", "*");
    ulfius_add_header_to_response(response, "Access-Control-Allow-Methods", "POST, OPTIONS");
    ulfius_add_header_to_response(response, "Access-Control-Allow-Headers", "Content-Type, Authorization");

    json_error_t error;
    json_t *json_in = ulfius_get_json_body_request(request, &error);
    if (!json_in) {
        ulfius_set_string_body_response(response, 400, 
            "{\"status\":\"error\",\"message\":\"JSON inválido\"}");
        return U_OK;
    }

    // Extraer username y password del JSON
    json_t *json_user = json_object_get(json_in, "username");
    json_t *json_pass = json_object_get(json_in, "password");
    
    if (!json_user || !json_pass || !json_is_string(json_user) || !json_is_string(json_pass)) {
        ulfius_set_string_body_response(response, 400, 
            "{\"status\":\"error\",\"message\":\"Faltan 'username' o 'password'\"}");
        json_decref(json_in);
        return U_OK;
    }

    const char *username = json_string_value(json_user);
    const char *password = json_string_value(json_pass);

    //  AUTENTICACIÓN SIMULADA (sin PAM) para pruebas
    const char *user_role = NULL;
    int auth_success = 0;

    if (strcmp(username, "user1") == 0 && strcmp(password, "123") == 0) {
        user_role = "remote_view";
        auth_success = 1;
    } else if (strcmp(username, "user2") == 0 && strcmp(password, "123") == 0) {
        user_role = "remote_control";
        auth_success = 1;
    }

    if (auth_success && user_role) {
        // Autenticación exitosa - Crear sesión con token
        if (total_sessions < 100) {
            struct UserSession *new_session = &active_sessions[total_sessions++];
            strncpy(new_session->username, username, sizeof(new_session->username) - 1);
            strncpy(new_session->role, user_role, sizeof(new_session->role) - 1);
            create_random_token(new_session->token, sizeof(new_session->token));
            new_session->expiry_time = time(NULL) + 3600; // Token válido por 1 hora

            json_t *json_out = json_pack("{s:s, s:s, s:s}", 
                "status", "ok", 
                "role", user_role, 
                "token", new_session->token);
            ulfius_set_json_body_response(response, 200, json_out);
            json_decref(json_out);
        } else {
            ulfius_set_string_body_response(response, 500, 
                "{\"status\":\"error\",\"message\":\"Demasiadas sesiones activas\"}");
        }
    } else {
        // Autenticación fallida
        json_t *json_out = json_pack("{s:s, s:s}", "status", "error", "message", "Usuario o contraseña incorrectos");
        ulfius_set_json_body_response(response, 401, json_out);
        json_decref(json_out);
    }

    json_decref(json_in);
    return U_OK;
}

// GET /screenshot - Captura de pantalla en formato BMP
int callback_screenshot(const struct _u_request *request,
                        struct _u_response *response, void *user_data) {
    // Headers CORS
    ulfius_add_header_to_response(response, "Access-Control-Allow-Origin", "*");
    
    // Requiere rol remote_view o superior
    if (!check_user_authorization(request, "remote_view")) {
        ulfius_set_string_body_response(response, 403, "{\"error\":\"No autorizado\"}");
        return U_OK;
    }

    // Dimensiones máximas esperadas
    size_t max_width = 3840;
    size_t max_height = 2160;
    size_t buffer_size = sizeof(struct screenshot_buffer) + (max_width * max_height * 4);

    struct screenshot_buffer *screen_buf = malloc(buffer_size);
    if (!screen_buf) {
        ulfius_set_string_body_response(response, 500, "{\"error\":\"Sin memoria\"}");
        return U_OK;
    }

    memset(screen_buf, 0, buffer_size);
    screen_buf->capacity = buffer_size;

    // Llamar a la syscall de captura
    long syscall_result = syscall(syscall_capturar_pantalla, screen_buf);
    if (syscall_result < 0) {
        free(screen_buf);
        ulfius_set_string_body_response(response, 500, 
            "{\"error\":\"Error en syscall de captura de pantalla\"}");
        return U_OK;
    }

    // Convertir a formato BMP
    uint32_t bytes_per_row = screen_buf->meta.width * 3;
    uint32_t row_padding = (4 - (bytes_per_row % 4)) % 4;
    uint32_t image_size = (bytes_per_row + row_padding) * screen_buf->meta.height;
    uint32_t bmp_header_size = 54;
    uint32_t total_file_size = bmp_header_size + image_size;

    uint8_t *bmp_data = malloc(total_file_size);
    if (!bmp_data) {
        free(screen_buf);
        ulfius_set_string_body_response(response, 500, "{\"error\":\"Memoria insuficiente para BMP\"}");
        return U_OK;
    }

    // Construir header BMP
    memset(bmp_data, 0, total_file_size);
    bmp_data[0] = 'B'; 
    bmp_data[1] = 'M';
    *(uint32_t *)&bmp_data[2] = total_file_size;
    *(uint32_t *)&bmp_data[10] = bmp_header_size;
    *(uint32_t *)&bmp_data[14] = 40; // Tamaño del header DIB
    *(int32_t  *)&bmp_data[18] = screen_buf->meta.width;
    *(int32_t  *)&bmp_data[22] = -((int32_t)screen_buf->meta.height); // Invertido
    *(uint16_t *)&bmp_data[26] = 1;  // Planos de color
    *(uint16_t *)&bmp_data[28] = 24; // Bits por pixel (RGB)
    *(uint32_t *)&bmp_data[34] = image_size;

    // Copiar datos de píxeles (BGR)
    uint8_t *dest_ptr = bmp_data + bmp_header_size;
    for (uint32_t y = 0; y < screen_buf->meta.height; y++) {
        for (uint32_t x = 0; x < screen_buf->meta.width; x++) {
            uint8_t *pixel = screen_buf->pixel_data + y * screen_buf->meta.pitch + x * 4;
            *dest_ptr++ = pixel[0]; // B
            *dest_ptr++ = pixel[1]; // G
            *dest_ptr++ = pixel[2]; // R
        }
        // Padding de fila
        for (uint32_t p = 0; p < row_padding; p++) {
            *dest_ptr++ = 0;
        }
    }

    ulfius_add_header_to_response(response, "Content-Type", "image/bmp");
    ulfius_set_binary_body_response(response, 200, bmp_data, total_file_size);

    free(screen_buf);
    free(bmp_data);
    return U_OK;
}

// GET /cpu - Obtener uso de CPU
int callback_cpu(const struct _u_request *request,
                 struct _u_response *response, void *user_data) {
    // Headers CORS
    ulfius_add_header_to_response(response, "Access-Control-Allow-Origin", "*");
    
    // Requiere rol remote_view o superior
    if (!check_user_authorization(request, "remote_view")) {
        ulfius_set_string_body_response(response, 403, "{\"error\":\"No autorizado\"}");
        return U_OK;
    }

    int cpu_usage_percent = 0;
    long syscall_result = syscall(syscall_uso_cpu, &cpu_usage_percent);
    
    printf("[CPU] Syscall retornó: %ld, CPU Usage: %d%%\n", syscall_result, cpu_usage_percent);
    
    if (syscall_result < 0) {
        ulfius_set_string_body_response(response, 500, 
            "{\"error\":\"No se pudo obtener el uso de CPU\"}");
        return U_OK;
    }

    json_t *json_out = json_pack("{s:i}", "cpu_usage", cpu_usage_percent);
    ulfius_set_json_body_response(response, 200, json_out);
    json_decref(json_out);
    return U_OK;
}

// GET /ram - Obtener uso de RAM
int callback_ram(const struct _u_request *request,
                 struct _u_response *response, void *user_data) {
    // Headers CORS
    ulfius_add_header_to_response(response, "Access-Control-Allow-Origin", "*");
    
    // Requiere rol remote_view o superior
    if (!check_user_authorization(request, "remote_view")) {
        ulfius_set_string_body_response(response, 403, "{\"error\":\"No autorizado\"}");
        return U_OK;
    }

    int ram_usage_percent = 0;
    long syscall_result = syscall(syscall_uso_ram, &ram_usage_percent);
    
    // Leer /proc/meminfo para obtener valores detallados
    FILE *meminfo = fopen("/proc/meminfo", "r");
    long mem_total_kb = 0, mem_available_kb = 0;
    
    if (meminfo) {
        char line[256];
        while (fgets(line, sizeof(line), meminfo)) {
            if (sscanf(line, "MemTotal: %ld kB", &mem_total_kb) == 1) {
                // MemTotal encontrado
            } else if (sscanf(line, "MemAvailable: %ld kB", &mem_available_kb) == 1) {
                // MemAvailable encontrado
            }
        }
        fclose(meminfo);
    }
    
    // Convertir a bytes
    long mem_total_bytes = mem_total_kb * 1024;
    long mem_used_bytes = (mem_total_kb - mem_available_kb) * 1024;
    
    printf("[RAM] Syscall retornó: %ld, RAM Usage: %d%%, Total: %ld KB, Used: %ld KB\n", 
           syscall_result, ram_usage_percent, mem_total_kb, mem_total_kb - mem_available_kb);
    
    if (syscall_result < 0) {
        ulfius_set_string_body_response(response, 500, 
            "{\"error\":\"No se pudo obtener el uso de RAM\"}");
        return U_OK;
    }

    json_t *json_out = json_pack("{s:i, s:I, s:I}", 
        "ram_usage", ram_usage_percent,
        "ram_total", (json_int_t)mem_total_bytes,
        "ram_used", (json_int_t)mem_used_bytes);
    ulfius_set_json_body_response(response, 200, json_out);
    json_decref(json_out);
    return U_OK;
}

// GET /screen obtener resolución de pantalla
int callback_screen(const struct _u_request *request,
                    struct _u_response *response, void *user_data) {
    // Headers CORS
    ulfius_add_header_to_response(response, "Access-Control-Allow-Origin", "*");
    
    // Requiere rol remote_view o superior
    if (!check_user_authorization(request, "remote_view")) {
        ulfius_set_string_body_response(response, 403, "{\"error\":\"No autorizado\"}");
        return U_OK;
    }

    int screen_width = 0, screen_height = 0;
    syscall(syscall_resolucion_pantalla, &screen_width, &screen_height);

    json_t *json_out = json_pack("{s:i, s:i}", "width", screen_width, "height", screen_height);
    ulfius_set_json_body_response(response, 200, json_out);
    json_decref(json_out);

    return U_OK;
}

// POST /mouse  mover cursor y hacer click
int callback_mouse(const struct _u_request *request,
                   struct _u_response *response, void *user_data) {
    // Headers CORS
    ulfius_add_header_to_response(response, "Access-Control-Allow-Origin", "*");
    
    // Requiere rol remote_control
    if (!check_user_authorization(request, "remote_control")) {
        ulfius_set_string_body_response(response, 403, "{\"error\":\"No autorizado\"}");
        return U_OK;
    }

    json_error_t error;
    json_t *json_in = ulfius_get_json_body_request(request, &error);

    if (!json_in) {
        ulfius_set_string_body_response(response, 400, "{\"error\":\"JSON inválido\"}");
        return U_OK;
    }

    // Obtener coordenadas x, y y parámetro de click
    int mouse_x = json_integer_value(json_object_get(json_in, "x"));
    int mouse_y = json_integer_value(json_object_get(json_in, "y"));
    int click_type = json_integer_value(json_object_get(json_in, "click"));

    printf("[MOUSE] Recibido: x=%d, y=%d, click=%d\n", mouse_x, mouse_y, click_type);

    // Llamar a la syscall con los 3 parámetros
    long syscall_result = syscall(syscall_mover_mouse, mouse_x, mouse_y, click_type);
    
    printf("[MOUSE] Syscall retornó: %ld\n", syscall_result);

    json_t *json_out = json_pack("{s:s, s:i, s:i, s:i}", 
        "status", "ok", 
        "x", mouse_x, 
        "y", mouse_y, 
        "click", click_type);
    ulfius_set_json_body_response(response, 200, json_out);
    json_decref(json_in);
    json_decref(json_out);

    return U_OK;
}

// POST /key  enviar evento de teclado
int callback_key(const struct _u_request *request,
                 struct _u_response *response, void *user_data) {
    // Headers CORS
    ulfius_add_header_to_response(response, "Access-Control-Allow-Origin", "*");
    
    // Requiere rol remote_control
    if (!check_user_authorization(request, "remote_control")) {
        ulfius_set_string_body_response(response, 403, "{\"error\":\"No autorizado\"}");
        return U_OK;
    }

    json_error_t error;
    json_t *json_in = ulfius_get_json_body_request(request, &error);

    if (!json_in) {
        ulfius_set_string_body_response(response, 400, "{\"error\":\"JSON inválido\"}");
        return U_OK;
    }

    int keycode = json_integer_value(json_object_get(json_in, "keycode"));
    if (keycode == 0) {
        ulfius_set_string_body_response(response, 400, "{\"error\":\"Falta parámetro keycode\"}");
        json_decref(json_in);
        return U_OK;
    }

    // Llamar a la syscall de teclado
    syscall(syscall_enviar_tecla, keycode);

    json_t *json_out = json_pack("{s:s, s:i}", "status", "ok", "keycode", keycode);
    ulfius_set_json_body_response(response, 200, json_out);
    json_decref(json_in);
    json_decref(json_out);

    return U_OK;
}

// Callback para CORS preflight (GET y POST)
int cors_preflight(const struct _u_request *request, 
                   struct _u_response *response, 
                   void *user_data) {
    ulfius_add_header_to_response(response, "Access-Control-Allow-Origin", "*");
    ulfius_add_header_to_response(response, "Access-Control-Allow-Methods", "GET, POST, OPTIONS");
    ulfius_add_header_to_response(response, "Access-Control-Allow-Headers", "Content-Type, Authorization");
    return U_OK;
}

// Callback para OPTIONS (CORS preflight)
int callback_options(const struct _u_request *request, 
                     struct _u_response *response, 
                     void *user_data) {
    ulfius_add_header_to_response(response, "Access-Control-Allow-Origin", "*");
    ulfius_add_header_to_response(response, "Access-Control-Allow-Methods", "GET, POST, OPTIONS");
    ulfius_add_header_to_response(response, "Access-Control-Allow-Headers", "Content-Type, Authorization");
    response->status = 204;
    return U_OK;
}

/*************** MAIN ***************/
int main() {
    // Inicializar generador de números aleatorios para tokens
    srand(time(NULL));
    
    struct _u_instance instance;

    if (ulfius_init_instance(&instance, PORT, NULL, NULL) != U_OK) {
        fprintf(stderr, "Error iniciando el servidor\n");
        return 1;
    }

    // Configurar CORS para todos los endpoints
    ulfius_add_endpoint_by_val(&instance, "GET", "*", NULL, 0, &cors_preflight, NULL);
    ulfius_add_endpoint_by_val(&instance, "POST", "*", NULL, 0, &cors_preflight, NULL);
    ulfius_add_endpoint_by_val(&instance, "OPTIONS", "*", NULL, 0, &callback_options, NULL);

    // Endpoints de autenticación
    ulfius_add_endpoint_by_val(&instance, "POST", "/login", NULL, 0, &callback_login, NULL);
    
    // Endpoints de visualización (requieren remote_view o superior)
    ulfius_add_endpoint_by_val(&instance, "GET", "/screen", NULL, 0, &callback_screen, NULL);
    ulfius_add_endpoint_by_val(&instance, "GET", "/screenshot", NULL, 0, &callback_screenshot, NULL);
    ulfius_add_endpoint_by_val(&instance, "GET", "/cpu", NULL, 0, &callback_cpu, NULL);
    ulfius_add_endpoint_by_val(&instance, "GET", "/ram", NULL, 0, &callback_ram, NULL);
    
    // Endpoints de control (requieren remote_control)
    ulfius_add_endpoint_by_val(&instance, "POST", "/mouse", NULL, 0, &callback_mouse, NULL);
    ulfius_add_endpoint_by_val(&instance, "POST", "/key", NULL, 0, &callback_key, NULL);

    if (ulfius_start_framework(&instance) == U_OK) {
        printf("=======================================================\n");
        printf("  Servidor USAC Linux corriendo en http://localhost:%d\n", PORT);
        printf("=======================================================\n");
        printf("Endpoints disponibles:\n");
        printf("  Autenticación:\n");
        printf("    POST /login           - Autenticar usuario y obtener token\n");
        printf("\n");
        printf("  Visualización (requiere token con rol remote_view):\n");
        printf("    GET  /screen          - Obtener resolución de pantalla\n");
        printf("    GET  /screenshot      - Capturar pantalla (formato BMP)\n");
        printf("    GET  /cpu             - Obtener uso de CPU (%%)\n");
        printf("    GET  /ram             - Obtener uso de RAM (%%)\n");
        printf("\n");
        printf("  Control (requiere token con rol remote_control):\n");
        printf("    POST /mouse           - Mover cursor y hacer click\n");
        printf("    POST /key             - Enviar evento de teclado\n");
        printf("=======================================================\n");
        printf("Presiona ENTER para detener el servidor...\n");
        getchar();
    } else {
        fprintf(stderr, "Error al iniciar el framework\n");
    }

    ulfius_stop_framework(&instance);
    ulfius_clean_instance(&instance);

    return 0;
}