#ifndef PROVISIONING_CONTROLLER_H
#define PROVISIONING_CONTROLLER_H

#include "wifi_manager.h"

#define PROVISIONING_CONTROLLER_BODY_LIMIT 1024u
#define PROVISIONING_CONTROLLER_RESPONSE_CAPACITY 6144

typedef enum {
    PROVISIONING_CONTROLLER_GET = 0,
    PROVISIONING_CONTROLLER_POST,
    PROVISIONING_CONTROLLER_DELETE
} provisioning_controller_method_t;

typedef wifi_manager_result_t (*provisioning_controller_submit_fn)(
    void *context, const wifi_credentials_t *candidate, uint32_t now_ms);

typedef struct {
    wifi_manager_t *manager;
    provisioning_controller_submit_fn submit;
    void *submit_context;
} provisioning_controller_t;

typedef struct {
    provisioning_controller_method_t method;
    const char *path;
    const char *body;
    size_t body_length;
    uint32_t now_ms;
} provisioning_controller_request_t;

typedef struct {
    unsigned status;
    char body[PROVISIONING_CONTROLLER_RESPONSE_CAPACITY];
} provisioning_controller_response_t;

void provisioning_controller_init(provisioning_controller_t *controller,
                                  wifi_manager_t *manager,
                                  provisioning_controller_submit_fn submit,
                                  void *submit_context);
void provisioning_controller_handle(
    provisioning_controller_t *controller,
    const provisioning_controller_request_t *request,
    provisioning_controller_response_t *response);

#endif
