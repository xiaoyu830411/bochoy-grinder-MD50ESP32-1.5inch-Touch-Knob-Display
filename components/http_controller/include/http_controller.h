#ifndef HTTP_CONTROLLER_H
#define HTTP_CONTROLLER_H

#include "actions.h"
#include "settings_store.h"

#include <stddef.h>

#define HTTP_CONTROLLER_BODY_LIMIT 65536u

typedef enum {
    HTTP_CONTROLLER_GET = 0,
    HTTP_CONTROLLER_PUT
} http_controller_method_t;

typedef struct {
    http_controller_method_t method;
    const char *path;
    const char *body;
    size_t body_length;
} http_controller_request_t;

typedef struct {
    int status_code;
    char *body;
    size_t body_capacity;
    size_t body_length;
} http_controller_response_t;

typedef struct {
    actions_t *actions;
    recipe_store_t *store;
    grinder_device_t *device;
    settings_store_t *settings;
    const char *name;
} http_controller_t;

void http_controller_init(http_controller_t *controller, actions_t *actions,
                          recipe_store_t *store, grinder_device_t *device,
                          settings_store_t *settings, const char *name);
void http_controller_handle(http_controller_t *controller,
                            const http_controller_request_t *request,
                            http_controller_response_t *response);

#endif
