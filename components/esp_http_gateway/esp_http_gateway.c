#include "esp_http_gateway.h"

#include "display_dma.h"
#include "captive_dns_server.h"
#include "cJSON.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/task.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define HTTP_RETRY_DELAY_MS 1000u
#define HTTP_SERVER_STACK_SIZE 8192
#define HTTP_STOP_TASK_STACK_SIZE 3072

static const char *tag = "http_gateway";

static const char provisioning_page_start[] =
    "<!doctype html><html><head><meta charset=\"utf-8\">"
    "<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">"
    "<title></title><style>"
    ":root{color-scheme:light dark;font-family:sans-serif}"
    "body{margin:0;background:#171a1f;color:#e8ebef;display:grid;min-height:100vh;place-items:center}"
    "main{box-sizing:border-box;width:min(92vw,420px);padding:28px;background:#242931;border-radius:20px}"
    "h1{font-size:24px;margin:0 0 24px}form{display:grid;gap:12px}"
    "label{font-size:14px;color:#aeb7c4}input{box-sizing:border-box;width:100%;padding:13px;"
    "border:1px solid #485262;border-radius:9px;background:#171a1f;color:#e8ebef;font-size:16px}"
    "button{padding:13px;border:0;border-radius:9px;background:#8fc9bd;color:#10201c;font-size:16px}"
    "button.secondary{background:#3a424f;color:#e8ebef}button:disabled{opacity:.5}"
    "#status{min-height:24px;margin:4px 0;font-size:14px}"
    "#scan{display:grid;gap:10px;margin-bottom:16px}#scan-head{display:flex;gap:12px;align-items:center}"
    "#scan-status{flex:1;font-size:14px;color:#aeb7c4}#rescan{white-space:nowrap}"
    "#networks{display:grid;gap:8px;max-height:220px;overflow:auto}"
    "button.network{display:flex;justify-content:space-between;gap:12px;background:#3a424f;color:#e8ebef;text-align:left}"
    "button.network span{color:#c4ccd7;font-size:13px}"
    "</style></head><body><main><h1 id=\"title\"></h1>"
    "<section id=\"scan\"><div id=\"scan-head\"><span id=\"scan-status\" role=\"status\"></span>"
    "<button id=\"rescan\" class=\"secondary\" type=\"button\"></button></div>"
    "<div id=\"networks\"></div></section>"
    "<form id=\"form\" action=\"/provision\" method=\"post\">"
    "<label id=\"ssid-label\" for=\"ssid\"></label>"
    "<input id=\"ssid\" name=\"ssid\" maxlength=\"32\" required autocapitalize=\"off\">"
    "<label id=\"password-label\" for=\"password\"></label>"
    "<input id=\"password\" name=\"password\" type=\"password\" maxlength=\"63\">"
    "<p id=\"status\" role=\"status\"></p>"
    "<button id=\"submit\" type=\"submit\"></button>"
    "<button id=\"cancel\" class=\"secondary\" type=\"button\"></button>"
    "</form></main><script>const labels=";

static const char provisioning_page_end[] =
    ";const $=id=>document.getElementById(id);"
    "document.title=labels.title;$('title').textContent=labels.title;"
    "$('ssid-label').textContent=labels.ssid;$('password-label').textContent=labels.password;"
    "$('submit').textContent=labels.confirm;$('cancel').textContent=labels.cancel;"
    "$('rescan').textContent=labels.rescan;"
    "let busy=false,timer=0,scanBusy=false,scanTimer=0;"
    "function renderNetworks(items){const list=$('networks');list.replaceChildren();"
    "for(const network of items){const button=document.createElement('button');"
    "button.type='button';button.className='network';button.textContent=network.ssid;"
    "button.disabled=network.auth==='unsupported';"
    "if(network.auth!=='personal'){const meta=document.createElement('span');"
    "meta.textContent=network.auth==='open'?labels.open:labels.unsupported;button.append(meta)}"
    "button.addEventListener('click',()=>{$('ssid').value=network.ssid;"
    "if(network.auth==='open'){$('password').value=''}$('password').focus()});"
    "list.append(button)}}"
    "async function scan(method,polling=false){if(scanBusy&&!polling)return;"
    "clearTimeout(scanTimer);scanBusy=true;$('rescan').disabled=true;"
    "$('scan-status').textContent=labels.scanning;"
    "try{const r=await fetch('/scan',{method:method,cache:'no-store'});"
    "if(!r.ok)throw new Error();const data=await r.json();"
    "if(data.state==='scanning'){scanTimer=setTimeout(()=>scan('GET',true),700);return}"
    "scanBusy=false;$('rescan').disabled=false;"
    "if(data.state==='failed'){$('scan-status').textContent=labels.scanFailed;renderNetworks([]);return}"
    "renderNetworks(data.networks);"
    "$('scan-status').textContent=data.networks.length?'':labels.empty}"
    "catch(e){scanBusy=false;$('rescan').disabled=false;"
    "$('scan-status').textContent=labels.scanFailed}}"
    "$('rescan').addEventListener('click',()=>scan('POST'));"
    "scan('GET');"
    "function show(state){$('status').textContent=labels[state]||''}"
    "async function poll(){if(!busy)return;try{const r=await fetch('/provision',{cache:'no-store'});"
    "if(r.ok){const data=await r.json();show(data.state);if(data.state==='failed'){busy=false;"
    "$('submit').disabled=false;return}}}catch(e){}timer=setTimeout(poll,700)}"
    "$('form').addEventListener('submit',async event=>{event.preventDefault();if(busy)return;"
    "busy=true;$('submit').disabled=true;show('connecting');"
    "try{const r=await fetch('/provision',{method:'POST',headers:{'Content-Type':'application/json'},"
    "body:JSON.stringify({ssid:$('ssid').value,password:$('password').value})});"
    "if(r.ok){poll()}else{show('failed');busy=false;$('submit').disabled=false}}"
    "catch(e){show('failed');busy=false;$('submit').disabled=false}});"
    "$('cancel').addEventListener('click',async()=>{clearTimeout(timer);busy=false;"
    "$('submit').disabled=false;$('status').textContent='';"
    "try{await fetch('/provision',{method:'DELETE'})}catch(e){}});"
    "</script></body></html>";

static uint32_t monotonic_ms(void)
{
    return (uint32_t)(esp_timer_get_time() / 1000ULL);
}

static bool time_reached(uint32_t now_ms, uint32_t deadline)
{
    return (int32_t)(now_ms - deadline) >= 0;
}

static void lock_models(esp_http_gateway_t *gateway)
{
    if (gateway->lock.lock != NULL) {
        gateway->lock.lock(gateway->lock.context);
    }
}

static void unlock_models(esp_http_gateway_t *gateway)
{
    if (gateway->lock.unlock != NULL) {
        gateway->lock.unlock(gateway->lock.context);
    }
}

static const char *status_text(unsigned status)
{
    switch (status) {
    case 200:
        return "200 OK";
    case 202:
        return "202 Accepted";
    case 302:
        return "302 Found";
    case 400:
        return "400 Bad Request";
    case 404:
        return "404 Not Found";
    case 409:
        return "409 Conflict";
    case 413:
        return "413 Content Too Large";
    case 500:
        return "500 Internal Server Error";
    case 503:
        return "503 Service Unavailable";
    default:
        return "500 Internal Server Error";
    }
}

static esp_err_t send_json(httpd_req_t *request, unsigned status,
                           const char *body, size_t body_length)
{
    (void)httpd_resp_set_status(request, status_text(status));
    (void)httpd_resp_set_type(request, "application/json; charset=utf-8");
    (void)httpd_resp_set_hdr(request, "Connection", "close");
    (void)httpd_resp_set_hdr(request, "Cache-Control", "no-store");
    return httpd_resp_send(request, body, (ssize_t)body_length);
}

static esp_err_t send_error(httpd_req_t *request, unsigned status,
                            const char *code)
{
    char body[80];
    const int length = snprintf(body, sizeof(body), "{\"error\":\"%s\"}", code);
    return send_json(request, status, body, (size_t)length);
}

static esp_err_t receive_body(httpd_req_t *request, size_t limit, char **body)
{
    *body = NULL;
    if (request->content_len > limit) {
        return ESP_ERR_INVALID_SIZE;
    }
    char *buffer = heap_caps_malloc(request->content_len + 1,
                                    MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (buffer == NULL) {
        return ESP_ERR_NO_MEM;
    }
    size_t received = 0;
    while (received < request->content_len) {
        const int result = httpd_req_recv(request, buffer + received,
                                          request->content_len - received);
        if (result <= 0) {
            heap_caps_free(buffer);
            return result == HTTPD_SOCK_ERR_TIMEOUT ? ESP_ERR_TIMEOUT : ESP_FAIL;
        }
        received += (size_t)result;
    }
    buffer[received] = '\0';
    *body = buffer;
    return ESP_OK;
}

static wifi_manager_result_t submit_credentials(void *context,
                                                const wifi_credentials_t *candidate,
                                                uint32_t now_ms)
{
    return esp_wifi_gateway_submit(context, candidate, now_ms);
}

static esp_err_t provisioning_json(httpd_req_t *request,
                                   provisioning_controller_method_t method)
{
    esp_http_gateway_t *gateway = request->user_ctx;
    char *body = NULL;
    const esp_err_t read_result = receive_body(
        request, PROVISIONING_CONTROLLER_BODY_LIMIT, &body);
    if (read_result == ESP_ERR_INVALID_SIZE) {
        return send_error(request, 413, "body_too_large");
    }
    if (read_result == ESP_ERR_NO_MEM) {
        return send_error(request, 500, "internal_error");
    }
    if (read_result != ESP_OK) {
        return send_error(request, 400, "invalid_body");
    }

    provisioning_controller_response_t *response = heap_caps_malloc(
        sizeof(*response), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (response == NULL) {
        heap_caps_free(body);
        return send_error(request, 500, "internal_error");
    }
    lock_models(gateway);
    provisioning_controller_handle(
        &gateway->provisioning,
        &(provisioning_controller_request_t){
            .method = method,
            .path = request->uri,
            .body = body,
            .body_length = request->content_len,
            .now_ms = monotonic_ms(),
        },
        response);
    unlock_models(gateway);
    heap_caps_free(body);
    const esp_err_t result = send_json(request, response->status, response->body,
                                       strlen(response->body));
    heap_caps_free(response);
    return result;
}

static esp_err_t provisioning_get(httpd_req_t *request)
{
    return provisioning_json(request, PROVISIONING_CONTROLLER_GET);
}

static esp_err_t provisioning_post(httpd_req_t *request)
{
    return provisioning_json(request, PROVISIONING_CONTROLLER_POST);
}

static esp_err_t provisioning_delete(httpd_req_t *request)
{
    return provisioning_json(request, PROVISIONING_CONTROLLER_DELETE);
}

static esp_err_t provisioning_page(httpd_req_t *request)
{
    esp_http_gateway_t *gateway = request->user_ctx;
    cJSON *labels = cJSON_CreateObject();
    if (labels == NULL) {
        return send_error(request, 500, "internal_error");
    }

    lock_models(gateway);
    wifi_manager_touch_provisioning(gateway->wifi->manager, monotonic_ms());
    cJSON_AddStringToObject(labels, "title",
                            i18n_translate(gateway->i18n, "wifi.setup.title"));
    cJSON_AddStringToObject(labels, "ssid",
                            i18n_translate(gateway->i18n, "wifi.station.ssid"));
    cJSON_AddStringToObject(labels, "password",
                            i18n_translate(gateway->i18n, "wifi.station.password"));
    cJSON_AddStringToObject(labels, "confirm",
                            i18n_translate(gateway->i18n, "common.confirm"));
    cJSON_AddStringToObject(labels, "cancel",
                            i18n_translate(gateway->i18n, "common.cancel"));
    cJSON_AddStringToObject(labels, "connecting",
                            i18n_translate(gateway->i18n, "wifi.connecting"));
    cJSON_AddStringToObject(labels, "connected",
                            i18n_translate(gateway->i18n, "wifi.connected"));
    cJSON_AddStringToObject(labels, "failed",
                            i18n_translate(gateway->i18n, "wifi.failed"));
    cJSON_AddStringToObject(labels, "rescan",
                            i18n_translate(gateway->i18n, "wifi.scan.rescan"));
    cJSON_AddStringToObject(labels, "scanning",
                            i18n_translate(gateway->i18n, "wifi.scan.scanning"));
    cJSON_AddStringToObject(labels, "scanFailed",
                            i18n_translate(gateway->i18n, "wifi.scan.failed"));
    cJSON_AddStringToObject(labels, "unsupported",
                            i18n_translate(gateway->i18n, "wifi.scan.unsupported"));
    cJSON_AddStringToObject(labels, "open",
                            i18n_translate(gateway->i18n, "wifi.scan.open"));
    cJSON_AddStringToObject(labels, "empty",
                            i18n_translate(gateway->i18n, "wifi.scan.empty"));
    unlock_models(gateway);

    char *json = cJSON_PrintUnformatted(labels);
    cJSON_Delete(labels);
    if (json == NULL) {
        return send_error(request, 500, "internal_error");
    }
    (void)httpd_resp_set_type(request, "text/html; charset=utf-8");
    (void)httpd_resp_set_hdr(request, "Connection", "close");
    (void)httpd_resp_set_hdr(request, "Cache-Control", "no-store");
    (void)httpd_resp_set_hdr(
        request, "Content-Security-Policy",
        "default-src 'none'; script-src 'unsafe-inline'; style-src 'unsafe-inline'; "
        "connect-src 'self'; form-action 'self'; base-uri 'none'");
    esp_err_t result = httpd_resp_sendstr_chunk(request, provisioning_page_start);
    if (result == ESP_OK) {
        result = httpd_resp_sendstr_chunk(request, json);
    }
    if (result == ESP_OK) {
        result = httpd_resp_sendstr_chunk(request, provisioning_page_end);
    }
    if (result == ESP_OK) {
        result = httpd_resp_sendstr_chunk(request, NULL);
    }
    free(json);
    return result;
}

static esp_err_t captive_redirect(httpd_req_t *request)
{
    esp_http_gateway_t *gateway = request->user_ctx;
    (void)httpd_resp_set_status(request, status_text(302));
    (void)httpd_resp_set_hdr(request, "Location", "/");
    (void)httpd_resp_set_hdr(request, "Connection", "close");
    (void)httpd_resp_set_hdr(request, "Cache-Control", "no-store");
    (void)httpd_resp_set_type(request, "text/plain; charset=utf-8");
    lock_models(gateway);
    const char *body = i18n_translate(gateway->i18n, "wifi.setup.title");
    unlock_models(gateway);
    return httpd_resp_sendstr(request, body);
}

static esp_err_t handle_api(httpd_req_t *request, http_controller_method_t method)
{
    esp_http_gateway_t *gateway = request->user_ctx;
    char *body = NULL;
    const esp_err_t read_result = receive_body(
        request, HTTP_CONTROLLER_BODY_LIMIT, &body);
    if (read_result == ESP_ERR_INVALID_SIZE) {
        static const char too_large[] =
            "{\"error\":\"too_large\",\"maxBytes\":65536}";
        return send_json(request, 413, too_large, sizeof(too_large) - 1);
    }
    if (read_result == ESP_ERR_NO_MEM) {
        return send_error(request, 500, "internal_error");
    }
    if (read_result != ESP_OK) {
        return send_error(request, 400, "invalid_body");
    }

    char *response_body = heap_caps_malloc(HTTP_CONTROLLER_BODY_LIMIT,
                                           MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (response_body == NULL) {
        heap_caps_free(body);
        return send_error(request, 500, "internal_error");
    }
    http_controller_response_t response = {
        .body = response_body,
        .body_capacity = HTTP_CONTROLLER_BODY_LIMIT,
    };
    lock_models(gateway);
    http_controller_handle(
        gateway->api,
        &(http_controller_request_t){
            .method = method,
            .path = request->uri,
            .body = body,
            .body_length = request->content_len,
        },
        &response);
    unlock_models(gateway);
    heap_caps_free(body);
    const esp_err_t result = send_json(request, (unsigned)response.status_code,
                                       response.body, response.body_length);
    heap_caps_free(response_body);
    return result;
}

static esp_err_t api_get(httpd_req_t *request)
{
    return handle_api(request, HTTP_CONTROLLER_GET);
}

static esp_err_t api_put(httpd_req_t *request)
{
    return handle_api(request, HTTP_CONTROLLER_PUT);
}

static httpd_config_t server_config(uint16_t port)
{
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.server_port = port;
    config.max_open_sockets = 2;
    config.recv_wait_timeout = 10;
    config.send_wait_timeout = 10;
    config.max_uri_handlers = 8;
    config.stack_size = HTTP_SERVER_STACK_SIZE;
    config.lru_purge_enable = true;
    config.keep_alive_enable = false;
    config.uri_match_fn = httpd_uri_match_wildcard;
    return config;
}

static esp_err_t start_provisioning_server(esp_http_gateway_t *gateway)
{
    httpd_config_t config = server_config(80);
    esp_err_t result = httpd_start(&gateway->provisioning_server, &config);
    if (result != ESP_OK) {
        return result;
    }
    const httpd_uri_t routes[] = {
        {.uri = "/", .method = HTTP_GET, .handler = provisioning_page,
         .user_ctx = gateway},
        {.uri = "/provision", .method = HTTP_GET, .handler = provisioning_get,
         .user_ctx = gateway},
        {.uri = "/provision", .method = HTTP_POST, .handler = provisioning_post,
         .user_ctx = gateway},
        {.uri = "/provision", .method = HTTP_DELETE, .handler = provisioning_delete,
         .user_ctx = gateway},
        {.uri = "/scan", .method = HTTP_GET, .handler = provisioning_get,
         .user_ctx = gateway},
        {.uri = "/scan", .method = HTTP_POST, .handler = provisioning_post,
         .user_ctx = gateway},
        {.uri = "/*", .method = HTTP_GET, .handler = captive_redirect,
         .user_ctx = gateway},
    };
    for (size_t i = 0; i < sizeof(routes) / sizeof(routes[0]); ++i) {
        result = httpd_register_uri_handler(gateway->provisioning_server, &routes[i]);
        if (result != ESP_OK) {
            (void)httpd_stop(gateway->provisioning_server);
            gateway->provisioning_server = NULL;
            return result;
        }
    }
    result = captive_dns_start(&gateway->dns);
    if (result != ESP_OK) {
        (void)httpd_stop(gateway->provisioning_server);
        gateway->provisioning_server = NULL;
        return result;
    }
    return ESP_OK;
}

static esp_err_t start_api_server(esp_http_gateway_t *gateway)
{
    httpd_config_t config = server_config(8080);
    esp_err_t result = httpd_start(&gateway->api_server, &config);
    if (result != ESP_OK) {
        return result;
    }
    const httpd_uri_t routes[] = {
        {.uri = "/api/v1/*", .method = HTTP_GET, .handler = api_get,
         .user_ctx = gateway},
        {.uri = "/api/v1/*", .method = HTTP_PUT, .handler = api_put,
         .user_ctx = gateway},
    };
    for (size_t i = 0; i < sizeof(routes) / sizeof(routes[0]); ++i) {
        result = httpd_register_uri_handler(gateway->api_server, &routes[i]);
        if (result != ESP_OK) {
            (void)httpd_stop(gateway->api_server);
            gateway->api_server = NULL;
            return result;
        }
    }
    return ESP_OK;
}

static void stop_server_task(void *parameter)
{
    esp_http_stop_request_t *request = parameter;
    esp_http_gateway_t *gateway = request->gateway;
    request->result = httpd_stop(request->handle);
    if (request->result == ESP_OK && request->provisioning) {
        captive_dns_stop(&gateway->dns);
    }
    lock_models(gateway);
    if (request->result == ESP_OK) {
        request->handle = NULL;
        if (request->provisioning) {
            gateway->provisioning_retry_at = 0;
        } else {
            gateway->api_retry_at = 0;
        }
    }
    if (request->provisioning) {
        gateway->provisioning_stopping = false;
    } else {
        gateway->api_stopping = false;
    }
    unlock_models(gateway);
    vTaskDelete(NULL);
}

static void finish_server_stop(httpd_handle_t *server,
                               esp_http_stop_request_t *request,
                               bool stopping, uint32_t *retry_at,
                               uint32_t now_ms)
{
    if (stopping || *server != NULL || request->handle == NULL) {
        return;
    }
    *server = request->handle;
    request->handle = NULL;
    *retry_at = now_ms + HTTP_RETRY_DELAY_MS;
    ESP_LOGW(tag, "HTTP stop failed: %s", esp_err_to_name(request->result));
}

static void request_server_stop(esp_http_gateway_t *gateway,
                                httpd_handle_t *server,
                                esp_http_stop_request_t *request,
                                bool *stopping, uint32_t *retry_at,
                                uint32_t now_ms)
{
    request->gateway = gateway;
    request->handle = *server;
    request->provisioning = server == &gateway->provisioning_server;
    *server = NULL;
    *stopping = true;
    const BaseType_t created = xTaskCreate(
        stop_server_task, "httpd_stop", HTTP_STOP_TASK_STACK_SIZE, request,
        tskIDLE_PRIORITY + 2, NULL);
    if (created != pdPASS) {
        *server = request->handle;
        request->handle = NULL;
        *stopping = false;
        *retry_at = now_ms + HTTP_RETRY_DELAY_MS;
        ESP_LOGW(tag, "HTTP stop task creation failed");
    }
}

void esp_http_gateway_init(esp_http_gateway_t *gateway,
                           esp_wifi_gateway_t *wifi,
                           http_controller_t *api, i18n_t *i18n,
                           const esp_gateway_lock_t *lock)
{
    memset(gateway, 0, sizeof(*gateway));
    gateway->wifi = wifi;
    gateway->api = api;
    gateway->i18n = i18n;
    if (lock != NULL) {
        gateway->lock = *lock;
    }
    provisioning_controller_init(&gateway->provisioning, wifi->manager,
                                 submit_credentials, wifi);
}

void esp_http_gateway_process(esp_http_gateway_t *gateway, uint32_t now_ms)
{
    lock_models(gateway);
    finish_server_stop(&gateway->provisioning_server,
                       &gateway->provisioning_stop,
                       gateway->provisioning_stopping,
                       &gateway->provisioning_retry_at, now_ms);
    finish_server_stop(&gateway->api_server, &gateway->api_stop,
                       gateway->api_stopping, &gateway->api_retry_at, now_ms);
    const bool provisioning = gateway->wifi->manager->provisioning_active &&
                              gateway->wifi->manager->provisioning_ready;
    const bool api = !provisioning &&
                     gateway->wifi->manager->state == WIFI_STATE_CONNECTED &&
                     gateway->wifi->manager->ip[0] != '\0';
    const bool provisioning_stopping = gateway->provisioning_stopping;
    const bool api_stopping = gateway->api_stopping;
    unlock_models(gateway);

    if (provisioning && gateway->provisioning_server == NULL &&
        !provisioning_stopping &&
        time_reached(now_ms, gateway->provisioning_retry_at)) {
        const esp_err_t result = start_provisioning_server(gateway);
        if (result == ESP_OK) {
            display_dma_log_memory("provisioning_http_started");
        } else {
            display_dma_log_memory("provisioning_http_start_failed");
            ESP_LOGW(tag, "Provisioning HTTP start failed: %s",
                     esp_err_to_name(result));
            gateway->provisioning_retry_at = now_ms + HTTP_RETRY_DELAY_MS;
        }
    } else if (!provisioning && gateway->provisioning_server != NULL &&
               time_reached(now_ms, gateway->provisioning_retry_at)) {
        request_server_stop(gateway, &gateway->provisioning_server,
                            &gateway->provisioning_stop,
                            &gateway->provisioning_stopping,
                            &gateway->provisioning_retry_at, now_ms);
    }

    if (api && gateway->api_server == NULL && !api_stopping &&
        time_reached(now_ms, gateway->api_retry_at)) {
        const esp_err_t result = start_api_server(gateway);
        if (result == ESP_OK) {
            display_dma_log_memory("api_http_started");
        } else {
            display_dma_log_memory("api_http_start_failed");
            ESP_LOGW(tag, "API HTTP start failed: %s", esp_err_to_name(result));
            gateway->api_retry_at = now_ms + HTTP_RETRY_DELAY_MS;
        }
    } else if (!api && gateway->api_server != NULL &&
               time_reached(now_ms, gateway->api_retry_at)) {
        request_server_stop(gateway, &gateway->api_server, &gateway->api_stop,
                            &gateway->api_stopping, &gateway->api_retry_at,
                            now_ms);
    }
}
